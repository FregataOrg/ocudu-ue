// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "application.h"
#include "apps/helpers/config/config_yaml_schema.h"
#include "base_application.h"
#include "ocudu/support/config_parsers.h"
#include "ocudu/support/cpu_features.h"
#include "ocudu/support/sysinfo.h"
#include <yaml-cpp/yaml.h>

using namespace ocudu;
using namespace app_services;

application::application(std::string                     schema_title_,
                         std::string                     schema_id_slug_,
                         const application_capabilities& capabilities_) :
  schema_title(std::move(schema_title_)), schema_id_slug(std::move(schema_id_slug_)), capabilities(capabilities_)
{
}

application::~application() = default;

void application::init(int argc, char** argv)
{
  configure_cli11_generic_args();

  register_configuration_schema();

  configure_cli();

  instantiate_application_units();

  register_autoderive_configuration_callback();

  parse_arguments(argc, argv);

  if (is_dry_run_enabled()) {
    return;
  }

  check_json_metrics_and_remote_control_configuration();

  validate_configuration();

  set_up_logging();

  check_metrics();

  log_input_configuration();

  enable_app_tracer();

  if (capabilities.has_dpdk) {
    instantiate_dpdk_eal(argv);
  }

  if (capabilities.has_cgroups) {
    configure_cgroups();
  }

  instantiate_buffer_pool_service();

  cpu_features();

  instantiate_remote_control_server();

  instantiate_executor_metrics_service();

  instantiate_worker_manager();

  instantiate_io_broker();

  instantiate_timer_source();

  instantiate_layer_specific_pcaps();

  if (capabilities.has_schedtrace) {
    instantiate_schedtrace();
  }

  instantiate_gateways();

  if (capabilities.has_manager_of_timers) {
    instantiate_manager_of_timers();
  }

  if (capabilities.has_f1u_instances) {
    instantiate_f1_u_instances();
  }

  instantiate_resource_usage_service();

  add_metrics_to_metrics_service();

  if (capabilities.has_e2_client_gateways) {
    instantiate_e2_ap_client_gateways();
  }

  instantiate_units();

  instantiate_metrics_manager();

  instantiate_cmd_line_commands();

  instantiate_cmd_line_command_parser();

  connect_e1ap_to_o_cu_cp();

  connect_xnc_gateways_to_o_cu_cp();
}

void application::configure_cli11_generic_args()
{
  base_app().cli().config_formatter(create_yaml_config_parser());
  base_app().cli().allow_config_extras(CLI::config_extras_mode::error);
  base_app().configure_cli11_generic_args();
}

void application::register_configuration_schema()
{
  // Register the configuration-schema root so the add_* helpers capture the schema as options are declared.
  config_schema_root = std::make_unique<config::schema_node>(schema_title);
  app_helpers::register_config_schema(base_app().cli(), *config_schema_root, schema_id_slug);
}

void application::register_autoderive_configuration_callback()
{
  base_app().cli().callback([this]() { autoderive_configuration(); });
}

void application::parse_arguments(int argc, char** argv)
{
  if (int exit_code = base_app().parse_args(argc, argv)) {
    report_error("Invalid arguments. Exit code {}\n", exit_code);
  }
}

void application::enable_app_tracer(const std::string&      filename,
                                    unsigned                max_tracing_events_per_file,
                                    unsigned                nof_tracing_events_before_severe,
                                    ocudulog::basic_logger& logger)
{
  if (!filename.empty()) {
    app_tracer.enable_tracer(filename, max_tracing_events_per_file, nof_tracing_events_before_severe, logger);
  }
}

void application::check_metrics(bool metrics_enabled, bool metrics_consumers_enabled, ocudulog::basic_logger& logger)
{
  if (!metrics_enabled && metrics_consumers_enabled) {
    logger.warning("Logger or JSON metrics output enabled but no metrics will be reported as no layer was enabled");
    fmt::println("Logger or JSON metrics output enabled but no metrics will be reported as no layer was enabled");
  }
}

void application::set_up_logging(const std::string& filename)
{
  base_app().create_log_sink(filename);
}

void application::log_input_configuration(std::string_view app_label)
{
  ocudulog::basic_logger& config_logger = ocudulog::fetch_basic_logger("CONFIG");

  if (config_logger.debug.enabled()) {
    YAML::Node node;
    fill_input_configuration_yaml(node);
    config_logger.debug("{} input configuration (all values): \n{}", app_label, YAML::Dump(node));
  } else {
    config_logger.info("{} input configuration (only non-default values): \n{}",
                       app_label,
                       base_app().cli().config_to_str(false, false));
  }
}

void application::cpu_features(ocudulog::basic_logger& logger)
{
  // Log CPU architecture.
  cpu_architecture_info::get().print_cpu_info(logger);

  // Check and log included CPU features and check support by current CPU
  if (cpu_supports_included_features()) {
    logger.debug("Required CPU features: {}", get_cpu_feature_info());
  } else {
    // Quit here until we complete selection of the best matching implementation for the current CPU at runtime.
    logger.error("The CPU does not support the required CPU features that were configured during compile time: {} ",
                 get_cpu_feature_info());
    report_error("The CPU does not support the required CPU features that were configured during compile time: {}\n",
                 get_cpu_feature_info());
  }

  // Check some common causes of performance issues and print a warning if required.
  check_cpu_governor(logger);
  check_drm_kms_polling(logger);
}
