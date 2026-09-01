// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/application_tracer.h"

namespace YAML {
class Node;
}

namespace ocudu {

namespace config {
struct schema_node;
}

namespace app_services {

class base_application;

/// Common lifecycle interface implemented by every OCUDU application.
class application
{
public:
  /// Optional steps that only some applications need. \ref init only calls the matching hook when
  /// the flag is set; the owning application overrides only the hooks its capabilities enable.
  struct application_capabilities {
    /// Instantiates the DPDK EAL.
    bool has_dpdk = false;
    /// Configures cgroups.
    bool has_cgroups = false;
    /// Instantiates the scheduler event tracer.
    bool has_schedtrace = false;
    /// Instantiates the manager of timers driven by the PHY slot ticks.
    bool has_manager_of_timers = false;
    /// Instantiates the F1-U TEID allocators and local connector.
    bool has_f1u_instances = false;
    /// Instantiates the E2AP client gateways.
    bool has_e2_client_gateways = false;
  };

  application(std::string schema_title_, std::string schema_id_slug_, const application_capabilities& capabilities_);

  virtual ~application();

  /// \brief Initializes the application.
  ///
  /// This initialization is based on a fixed sequence of common steps. Having steps that will be virtual methods
  /// (that shall be implemented by the specific applications), and common steps that are implemented in this same
  /// application.
  void init(int argc, char** argv);

  /// Starts every application component.
  virtual void start() = 0;

  /// Blocks the calling thread until the application is requested to stop (e.g. SIGINT/SIGTERM).
  virtual void wait_running() = 0;

  /// Stops every application component.
  virtual void stop() = 0;

protected:
  /// Enables the application tracer if needed.
  void enable_app_tracer(const std::string&      filename,
                         unsigned                max_tracing_events_per_file,
                         unsigned                nof_tracing_events_before_severe,
                         ocudulog::basic_logger& logger);

  /// Checks if metrics and metrics consumer are enabled.
  void check_metrics(bool metrics_enabled, bool metrics_consumers_enabled, ocudulog::basic_logger& logger);

  /// Sets up the logging system.
  void set_up_logging(const std::string& filename);

  /// Logs the input configuration of the application.
  void log_input_configuration(std::string_view app_label);

  /// Checks the CPU features of the application.
  void cpu_features(ocudulog::basic_logger& logger);

private:
  /// Configures the CLI11 generic arguments.
  void configure_cli11_generic_args();

  /// Registers the CLI configuration schema.
  void register_configuration_schema();

  /// Registers the auto-derive configuration callback.
  void register_autoderive_configuration_callback();

  /// Parses the incoming arguments.
  void parse_arguments(int argc, char** argv);

  /// Accessor to the owning application's \ref base_application, used by the common steps above.
  virtual base_application& base_app() = 0;

  /// Configures the CLI configuration.
  virtual void configure_cli() = 0;

  /// Instantiate the application units.
  virtual void instantiate_application_units() = 0;

  /// Auto-derives the application configuration.
  virtual void autoderive_configuration() = 0;

  /// Returns true if the dry-run is enabled.
  virtual bool is_dry_run_enabled() const = 0;

  /// Check the JSON metrics and remote control configuration.
  virtual void check_json_metrics_and_remote_control_configuration() = 0;

  /// Validates the application configuration.
  virtual void validate_configuration() = 0;

  /// Sets up the logging framework.
  virtual void set_up_logging() = 0;

  /// Checks the application metrics.
  virtual void check_metrics() = 0;

  /// Fills the input configuration YAML for the given node.
  virtual void fill_input_configuration_yaml(YAML::Node& node) = 0;

  /// Logs the input application configuration.
  virtual void log_input_configuration() = 0;

  /// Enables the application tracer.
  virtual void enable_app_tracer() = 0;

  /// Instantiates the buffer pool service.
  virtual void instantiate_buffer_pool_service() = 0;

  /// Handles the CPU features.
  virtual void cpu_features() = 0;

  /// Instantiates the remote control server.
  virtual void instantiate_remote_control_server() = 0;

  /// Instantiates the executor metrics service.
  virtual void instantiate_executor_metrics_service() = 0;

  /// Instantiates the worker manager.
  virtual void instantiate_worker_manager() = 0;

  /// Instantiates the I/O broker.
  virtual void instantiate_io_broker() = 0;

  /// Instantiates the timer source.
  virtual void instantiate_timer_source() = 0;

  /// Instantiates the layer specific PCAPs.
  virtual void instantiate_layer_specific_pcaps() = 0;

  /// Instantiates the gateways.
  virtual void instantiate_gateways() = 0;

  /// Instantiates the resource usage service.
  virtual void instantiate_resource_usage_service() = 0;

  /// Adds the metrics to the metrics service.
  virtual void add_metrics_to_metrics_service() = 0;

  /// Instantiate the units.
  virtual void instantiate_units() = 0;

  /// Instantiates the metrics manager.
  virtual void instantiate_metrics_manager() = 0;

  /// Instantiates the command line commands.
  virtual void instantiate_cmd_line_commands() = 0;

  /// Instantiate the command line command parser.
  virtual void instantiate_cmd_line_command_parser() = 0;

  /// Connects the E1AP to the O CU CP.
  virtual void connect_e1ap_to_o_cu_cp() = 0;

  /// Connects the XNC gateways to the O CU CP.
  virtual void connect_xnc_gateways_to_o_cu_cp() = 0;

  /// Capability-gated steps: default to a no-op; overridden only by applications that declare the
  /// matching capability.

  /// Instantiates the DPDK EAL.
  virtual void instantiate_dpdk_eal(char** argv) {}

  /// Configures the c-groups.
  virtual void configure_cgroups() {}

  /// Instantiates the scheduler trace.
  virtual void instantiate_schedtrace() {}

  /// Instantiates the manager of timers.
  virtual void instantiate_manager_of_timers() {}

  /// Instantiates the F1-U instances.
  virtual void instantiate_f1_u_instances() {}

  /// Instantiates the E2-AP cliente gateways.
  virtual void instantiate_e2_ap_client_gateways() {}

private:
  std::string              schema_title;
  std::string              schema_id_slug;
  application_capabilities capabilities;

  std::unique_ptr<config::schema_node> config_schema_root;
  application_tracer                   app_tracer;
};

} // namespace app_services
} // namespace ocudu
