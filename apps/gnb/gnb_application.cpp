// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "gnb_application.h"
#include "apps/gnb/gnb_appconfig.h"
#include "apps/gnb/gnb_appconfig_cli11_schema.h"
#include "apps/gnb/gnb_appconfig_translators.h"
#include "apps/gnb/gnb_appconfig_validators.h"
#include "apps/gnb/gnb_appconfig_yaml_writer.h"
#include "apps/helpers/e2/e2_config_translators.h"
#include "apps/helpers/network/sctp_config_translators.h"
#include "apps/services/app_resource_usage/app_resource_usage.h"
#include "apps/services/base_application/base_application.h"
#include "apps/services/buffer_pool/buffer_pool_manager.h"
#include "apps/services/cmdline/cmdline_command_dispatcher.h"
#include "apps/services/metrics/metrics_manager.h"
#include "apps/services/metrics/metrics_notifier_proxy.h"
#include "apps/services/remote_control/remote_server.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/services/worker_manager/worker_manager_config.h"
#include "apps/units/flexible_o_du/flexible_o_du_application_unit.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_config.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_unit_pcap_factory.h"
#include "apps/units/o_cu_cp/o_cu_cp_application_unit.h"
#include "apps/units/o_cu_cp/o_cu_cp_unit_config.h"
#include "apps/units/o_cu_cp/pcap_factory.h"
#include "apps/units/o_cu_up/cu_up/cu_up_unit_config.h"
#include "apps/units/o_cu_up/o_cu_up_application_unit.h"
#include "apps/units/o_cu_up/o_cu_up_unit_config.h"
#include "apps/units/o_cu_up/pcap_factory.h"
#include "ocudu/cu_cp/cu_cp_operation_controller.h"
#include "ocudu/du/du_high/du_high_clock_controller.h"
#include "ocudu/du/du_operation_controller.h"
#include "ocudu/e1ap/gateways/e1_local_connector_factory.h"
#include "ocudu/e2/gateways/e2_network_client_factory.h"
#include "ocudu/f1ap/gateways/f1c_local_connector_factory.h"
#include "ocudu/f1u/local_connector/f1u_local_connector.h"
#include "ocudu/gateways/sctp_network_gateway.h"
#include "ocudu/gtpu/gtpu_teid_pool_factory.h"
#include "ocudu/instrumentation/traces/scheduler_event_tracer.h"
#include "ocudu/support/io/io_broker_factory.h"
#include "ocudu/xnap/gateways/xnc_network_gateway_factory.h"
#include <string_view>
#ifdef DPDK_FOUND
#include "ocudu/hal/dpdk/dpdk_eal_factory.h"
#endif
// Include ThreadSanitizer (TSAN) options if thread sanitization is enabled.
// This include is not unused - it helps prevent false alarms from the thread sanitizer.
#include "ocudu/support/tsan_options.h"

using namespace ocudu;

namespace {

void autoderive_slicing_args(du_high_unit_config& du_hi_cfg, cu_cp_unit_config& cu_cp_config)
{
  std::vector<s_nssai_t> du_slices;
  for (const auto& cell_cfg : du_hi_cfg.cells_cfg) {
    for (const auto& slice : cell_cfg.cell.slice_cfg) {
      s_nssai_t nssai{slice_service_type{slice.sst}, slice_differentiator::create(slice.sd).value()};
      if (du_slices.end() == std::find(du_slices.begin(), du_slices.end(), nssai)) {
        du_slices.push_back(nssai);
      }
    }
  }
  // NOTE: A CU-CP can serve more slices than slices configured in the DU cells.
  // [Implementation-defined] Ensure that all slices served by DU cells are part of CU-CP served slices.
  for (const auto& slice : du_slices) {
    if (cu_cp_config.slice_cfg.end() ==
        std::find(cu_cp_config.slice_cfg.begin(), cu_cp_config.slice_cfg.end(), slice)) {
      cu_cp_config.slice_cfg.push_back(slice);
    }
  }
}

void autoderive_cu_up_parameters_after_parsing(cu_up_unit_config& cu_up_cfg, const cu_cp_unit_config& cu_cp_cfg)
{
  // If no UPF is configured, we set the UPF configuration from the CU-CP AMF configuration.
  if (cu_up_cfg.ngu_cfg.ngu_socket_cfg.empty()) {
    cu_up_unit_ngu_socket_config sock_cfg;
    // If multiple AMF addresses are configured for SCTP multihoming, we use first address from the list.
    sock_cfg.bind_addr = cu_cp_cfg.amf_config.amf.bind_addrs[0];
    cu_up_cfg.ngu_cfg.ngu_socket_cfg.push_back(sock_cfg);
  }
  // If no PLMN list is configured, derive it from the CU-CP supported TAs.
  if (cu_up_cfg.plmn_list.empty()) {
    for (const auto& ta : cu_cp_cfg.amf_config.amf.supported_tas) {
      for (const auto& plmn_item : ta.plmn_list) {
        if (std::find(cu_up_cfg.plmn_list.begin(), cu_up_cfg.plmn_list.end(), plmn_item.plmn_id) ==
            cu_up_cfg.plmn_list.end()) {
          cu_up_cfg.plmn_list.push_back(plmn_item.plmn_id);
        }
      }
    }
  }
}
} // namespace

/// \brief Private implementation of \ref gnb_application.
///
/// Every field below is the class-member equivalent of a local variable that used to live in gnb.cpp's main().
/// Field declaration order intentionally mirrors that local-variable declaration order: members are destroyed in
/// reverse declaration order, exactly like locals going out of scope at the end of main() used to be, and that
/// order is what makes shutdown (gateways before workers, PCAPs after the units that write to them, ...) correct.
struct gnb_application::impl {
  static constexpr std::string_view app_name = "gNB";

  app_services::base_application base_app{app_name, "OCUDU gNB application"};

  gnb_appconfig gnb_cfg;

  std::unique_ptr<o_cu_cp_application_unit>       o_cu_cp_app_unit;
  std::unique_ptr<o_cu_up_application_unit>       o_cu_up_app_unit;
  std::unique_ptr<flexible_o_du_application_unit> o_du_app_unit;

#ifdef DPDK_FOUND
  std::unique_ptr<dpdk::dpdk_eal> eal;
#endif

  std::unique_ptr<app_services::buffer_pool_manager> buffer_pool_service;

  timer_manager app_timers{1024};

  app_services::metrics_notifier_proxy_impl metrics_notifier_forwarder;

  std::unique_ptr<app_services::remote_server> remote_control_server;
  app_services::remote_server_metrics_gateway* remote_server_gateway;

  app_services::executor_metrics_service_and_metrics exec_metrics_service;

  std::vector<app_services::metrics_config> metrics_configs;

  std::unique_ptr<worker_manager> workers;

  std::unique_ptr<io_broker> epoll_broker;

  std::unique_ptr<mac_clock_controller> time_ctrl;

  o_cu_cp_dlt_pcaps   cu_cp_dlt_pcaps;
  o_cu_up_dlt_pcaps   cu_up_dlt_pcaps;
  flexible_o_du_pcaps du_pcaps;

  std::vector<std::unique_ptr<ocucp::xnc_connection_gateway>> xnc_gws;

  std::unique_ptr<f1c_local_connector> f1c_gw;
  std::unique_ptr<e1_local_connector>  e1_gw;

  timer_manager* cu_timers;

  std::unique_ptr<gtpu_teid_pool> cu_f1u_teid_allocator;
  std::unique_ptr<gtpu_teid_pool> du_f1u_teid_allocator;

  std::unique_ptr<f1u_local_connector> f1u_conn;

  app_services::app_resource_usage_service app_resource_usage_service;

  std::unique_ptr<e2_connection_client> e2_gw_du;
  std::unique_ptr<e2_connection_client> e2_gw_cu_cp;
  std::unique_ptr<e2_connection_client> e2_gw_cu_up;

  o_cu_cp_unit_dependencies o_cucp_deps;
  o_cu_cp_unit              o_cucp_unit;

  o_cu_up_unit_dependencies o_cuup_deps;
  o_cu_up_unit              o_cuup_unit;

  o_du_unit_dependencies o_du_deps;
  o_du_unit              odu_unit;

  std::unique_ptr<app_services::metrics_manager> metrics_mngr;

  std::vector<std::unique_ptr<app_services::cmdline_command>> commands;

  std::unique_ptr<app_services::cmdline_command_dispatcher> command_parser;

  /// Runs every autoderivation function. Equivalent of gnb.cpp's former CLI11 parsing callback.
  void autoderive_configuration()
  {
    autoderive_gnb_parameters_after_parsing(base_app.cli(), gnb_cfg);

    cu_cp_unit_config& cu_cp_cfg = o_cu_cp_app_unit->get_o_cu_cp_unit_config().cucp_cfg;

    autoderive_slicing_args(o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config, cu_cp_cfg);
    o_du_app_unit->on_configuration_parameters_autoderivation(base_app.cli());

    // If test mode is enabled, we auto-enable "no_core" option and generate an AMF config with no core.
    if (o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config.is_testmode_enabled()) {
      cu_cp_cfg.amf_config.no_core = true;
    } else {
      // If no-core or the default supported tas are configured, and we are not using testmode, this will set the
      // supported TAs from the DU cell configuration.
      if (cu_cp_cfg.amf_config.no_core || cu_cp_cfg.amf_config.amf.is_default_supported_tas) {
        autoderive_supported_tas_for_amf_from_du_cells(o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config,
                                                       cu_cp_cfg);
      }
    }

    o_cu_cp_app_unit->on_configuration_parameters_autoderivation(base_app.cli());
    o_cu_up_app_unit->on_configuration_parameters_autoderivation(base_app.cli());
    autoderive_cu_up_parameters_after_parsing(o_cu_up_app_unit->get_o_cu_up_unit_config().cu_up_cfg, cu_cp_cfg);
  }

  /// Registers the common/unit loggers. Equivalent of gnb.cpp's former free `register_app_logs` function.
  void register_app_logs()
  {
    const logger_appconfig& log_cfg = gnb_cfg.log_cfg;

    static const std::array<const std::string, 6> lib_channel_ids = {
        "ALL", "SCTP-GW", "IO-EPOLL", "UDP-GW", "PCAP", "ASN1"};

    base_app.register_common_app_logs(
        log_cfg, "GNB", lib_channel_ids, gnb_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg);

    auto& e2ap_logger = ocudulog::fetch_basic_logger("E2AP", false);
    e2ap_logger.set_level(log_cfg.e2ap_level);
    e2ap_logger.set_hex_dump_max_size(log_cfg.hex_max_size);

    // Register units logs.
    o_cu_cp_app_unit->on_loggers_registration();
    o_cu_up_app_unit->on_loggers_registration();
    o_du_app_unit->on_loggers_registration();
  }
};

gnb_application::gnb_application() :
  application("OCUDU 5G gNB configuration",
              "gnb",
              application_capabilities{.has_dpdk               = true,
                                       .has_schedtrace         = true,
                                       .has_manager_of_timers  = true,
                                       .has_f1u_instances      = true,
                                       .has_e2_client_gateways = true}),
  pimpl(std::make_unique<impl>())
{
}

gnb_application::~gnb_application() {}

void gnb_application::start()
{
  ocudulog::basic_logger& gnb_logger = ocudulog::fetch_basic_logger("GNB");
  ocucp::o_cu_cp&         o_cucp_obj = *pimpl->o_cucp_unit.unit;
  ocuup::o_cu_up&         o_cuup_obj = *pimpl->o_cuup_unit.unit;
  odu::du&                o_du_obj   = *pimpl->odu_unit.unit;

  // Start O-CU-CP.
  gnb_logger.info("Starting CU-CP...");
  o_cucp_obj.get_operation_controller().start();
  gnb_logger.info("CU-CP started successfully");

  // Check connection to AMF.
  if (not o_cucp_obj.get_cu_cp().get_ng_handler().amfs_are_connected()) {
    report_error("CU-CP failed to connect to AMF");
  }

  // Configure the remote commands and start the service.
  if (pimpl->remote_control_server) {
    pimpl->remote_control_server->add_commands(pimpl->odu_unit.commands.remote);
    pimpl->remote_control_server->get_operation_controller().start();
  }

  // Connect F1-C to O-CU-CP and start listening for new F1-C connection requests.
  pimpl->f1c_gw->attach_cu_cp(o_cucp_obj.get_cu_cp().get_f1c_handler());

  // Start O-CU-UP.
  o_cuup_obj.get_operation_controller().start();

  // Start processing.
  o_du_obj.get_operation_controller().start();

  // Start metrics manager.
  pimpl->metrics_mngr->start();
}

void gnb_application::wait_running()
{
  ocudulog::basic_logger& gnb_logger = ocudulog::fetch_basic_logger("GNB");

  auto exec_metrics_session =
      pimpl->exec_metrics_service.service
          ? pimpl->exec_metrics_service.service->create_session(pimpl->workers->get_metrics_executor())
          : app_services::app_executor_metrics_service::create_dummy_session();
  pimpl->base_app.run_until_stopped(pimpl->gnb_cfg.log_cfg.filename,
                                    gnb_logger,
                                    pimpl->gnb_cfg.log_cfg.all_level,
                                    pimpl->gnb_cfg.log_cfg.flush_app_banner);
}

void gnb_application::stop()
{
  ocudulog::basic_logger& gnb_logger = ocudulog::fetch_basic_logger("GNB");
  ocucp::o_cu_cp&         o_cucp_obj = *pimpl->o_cucp_unit.unit;
  ocuup::o_cu_up&         o_cuup_obj = *pimpl->o_cuup_unit.unit;
  odu::du&                o_du_obj   = *pimpl->odu_unit.unit;

  // Stop metrics manager.
  pimpl->metrics_mngr->stop();

  // Stop remote control server.
  if (pimpl->remote_control_server) {
    pimpl->remote_control_server->get_operation_controller().stop();
  }

  // Stop DU activity.
  o_du_obj.get_operation_controller().stop();

  // Stop O-CU-UP activity.
  o_cuup_obj.get_operation_controller().stop();

  // Stop O-CU-CP activity.
  o_cucp_obj.get_operation_controller().stop();

  // Stop gateway SCTP servers.
  pimpl->f1c_gw->stop();
  pimpl->e1_gw->stop();
  // Xn-C gateway is stopped by Xn-C connection manager.

  // The layer-specific PCAPs (pimpl->cu_cp_dlt_pcaps, pimpl->cu_up_dlt_pcaps, pimpl->du_pcaps) are closed and
  // flushed by their own destructors when this application object is destroyed.
  gnb_logger.info("Closing PCAP files...");

  ocudulog::flush();
}

app_services::base_application& gnb_application::base_app()
{
  return pimpl->base_app;
}

void gnb_application::configure_cli()
{
  // Configure CLI11 with the gNB application configuration schema.
  configure_cli11_with_gnb_appconfig_schema(pimpl->base_app.cli(), pimpl->gnb_cfg);
}

void gnb_application::instantiate_application_units()
{
  pimpl->o_cu_cp_app_unit = create_o_cu_cp_application_unit("gnb");
  pimpl->o_cu_cp_app_unit->on_parsing_configuration_registration(pimpl->base_app.cli());

  pimpl->o_cu_up_app_unit = create_o_cu_up_application_unit("gnb");
  pimpl->o_cu_up_app_unit->on_parsing_configuration_registration(pimpl->base_app.cli());

  pimpl->o_du_app_unit = create_flexible_o_du_application_unit("gnb");
  pimpl->o_du_app_unit->on_parsing_configuration_registration(pimpl->base_app.cli());
}

void gnb_application::autoderive_configuration()
{
  pimpl->autoderive_configuration();
}

bool gnb_application::is_dry_run_enabled() const
{
  return pimpl->gnb_cfg.enable_dryrun;
}

void gnb_application::check_json_metrics_and_remote_control_configuration()
{
  if (pimpl->gnb_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg.enable_json_metrics &&
      !pimpl->gnb_cfg.remote_control_config.enabled) {
    fmt::println("NOTE: No JSON metrics will be generated as the remote server is disabled");
  }
}

void gnb_application::validate_configuration()
{
  if (!validate_appconfig(pimpl->gnb_cfg) || !pimpl->o_cu_cp_app_unit->on_configuration_validation() ||
      !pimpl->o_cu_up_app_unit->on_configuration_validation(not pimpl->gnb_cfg.trace_cfg.filename.empty()) ||
      !pimpl->o_du_app_unit->on_configuration_validation() ||
      !validate_plmn_and_tacs(pimpl->o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config,
                              pimpl->o_cu_cp_app_unit->get_o_cu_cp_unit_config().cucp_cfg)) {
    report_error("Invalid configuration detected.\n");
  }
}

void gnb_application::set_up_logging()
{
  application::set_up_logging(pimpl->gnb_cfg.log_cfg.filename);
  pimpl->register_app_logs();
}

void gnb_application::check_metrics()
{
  bool metrics_enabled =
      pimpl->o_cu_cp_app_unit->are_metrics_enabled() || pimpl->o_cu_up_app_unit->are_metrics_enabled() ||
      pimpl->o_du_app_unit->are_metrics_enabled() || pimpl->gnb_cfg.metrics_cfg.rusage_config.enable_app_usage;

  application::check_metrics(metrics_enabled,
                             pimpl->gnb_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg.enabled(),
                             ocudulog::fetch_basic_logger("GNB"));
}

void gnb_application::fill_input_configuration_yaml(YAML::Node& node)
{
  fill_gnb_appconfig_in_yaml_schema(node, pimpl->gnb_cfg);
  pimpl->o_cu_cp_app_unit->dump_config(node);
  pimpl->o_cu_up_app_unit->dump_config(node);
  pimpl->o_du_app_unit->dump_config(node);
}

void gnb_application::log_input_configuration()
{
  application::log_input_configuration("gNB");
}

void gnb_application::enable_app_tracer()
{
  application::enable_app_tracer(pimpl->gnb_cfg.trace_cfg.filename,
                                 pimpl->gnb_cfg.trace_cfg.max_tracing_events_per_file,
                                 pimpl->gnb_cfg.trace_cfg.nof_tracing_events_before_severe,
                                 ocudulog::fetch_basic_logger("GNB"));
}

void gnb_application::instantiate_dpdk_eal(char** argv)
{
#ifdef DPDK_FOUND
  if (pimpl->gnb_cfg.hal_config) {
    // Prepend the application name in argv[0] as it is expected by EAL.
    pimpl->eal = dpdk::create_dpdk_eal(std::string(argv[0]) + " " + pimpl->gnb_cfg.hal_config->eal_args,
                                       ocudulog::fetch_basic_logger("EAL", false));
  }
#endif
}

void gnb_application::instantiate_buffer_pool_service()
{
  pimpl->buffer_pool_service = std::make_unique<app_services::buffer_pool_manager>(pimpl->gnb_cfg.buffer_pool_config);
}

void gnb_application::cpu_features()
{
  application::cpu_features(ocudulog::fetch_basic_logger("GNB"));
}

void gnb_application::instantiate_remote_control_server()
{
  pimpl->remote_control_server = app_services::create_remote_server(pimpl->gnb_cfg.remote_control_config);
  pimpl->remote_server_gateway =
      pimpl->remote_control_server ? pimpl->remote_control_server->get_metrics_gateway() : nullptr;
}

void gnb_application::instantiate_executor_metrics_service()
{
  pimpl->exec_metrics_service = build_executor_metrics_service(pimpl->metrics_notifier_forwarder,
                                                               pimpl->app_timers,
                                                               pimpl->gnb_cfg.metrics_cfg.executors_metrics_cfg,
                                                               pimpl->remote_server_gateway);
  pimpl->metrics_configs      = std::move(pimpl->exec_metrics_service.metrics);
}

void gnb_application::instantiate_worker_manager()
{
  worker_manager_config worker_manager_cfg;
  pimpl->o_cu_cp_app_unit->fill_worker_manager_config(worker_manager_cfg);
  pimpl->o_cu_up_app_unit->fill_worker_manager_config(worker_manager_cfg);
  pimpl->o_du_app_unit->fill_worker_manager_config(worker_manager_cfg);
  fill_gnb_worker_manager_config(worker_manager_cfg, pimpl->gnb_cfg);
  worker_manager_cfg.app_timers                    = &pimpl->app_timers;
  worker_manager_cfg.exec_metrics_channel_registry = pimpl->exec_metrics_service.channel_registry;
  pimpl->workers                                   = std::make_unique<worker_manager>(worker_manager_cfg);
}

void gnb_application::instantiate_io_broker()
{
  const auto&      main_pool_cpu_mask = pimpl->gnb_cfg.expert_execution_cfg.affinities.main_pool_cpu_cfg.mask;
  io_broker_config io_broker_cfg(os_thread_realtime_priority::min() + 5, main_pool_cpu_mask);
  pimpl->epoll_broker = create_io_broker(io_broker_type::epoll, io_broker_cfg);
}

void gnb_application::instantiate_timer_source()
{
  pimpl->time_ctrl = odu::create_du_high_clock_controller(
      pimpl->app_timers, *pimpl->epoll_broker, pimpl->workers->get_timer_source_executor());
}

void gnb_application::instantiate_layer_specific_pcaps()
{
  // In the gNB app, there is no point in instantiating two pcaps for each node of E1 and F1.
  // We disable one accordingly.
  pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config().cu_up_cfg.pcap_cfg.disable_e1_pcaps();
  pimpl->o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config.pcaps.disable_f1_pcaps();
  pimpl->cu_cp_dlt_pcaps = create_o_cu_cp_dlt_pcap(pimpl->o_cu_cp_app_unit->get_o_cu_cp_unit_config(),
                                                   pimpl->workers->get_cu_cp_pcap_executors(),
                                                   pimpl->base_app.cleanup_dispatcher());
  pimpl->cu_up_dlt_pcaps = create_o_cu_up_dlt_pcaps(pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config(),
                                                    pimpl->workers->get_cu_up_pcap_executors(),
                                                    pimpl->base_app.cleanup_dispatcher());
  pimpl->du_pcaps        = create_o_du_pcaps(pimpl->o_du_app_unit->get_o_du_high_unit_config(),
                                      pimpl->workers->get_du_pcap_executors(),
                                      pimpl->base_app.cleanup_dispatcher());
}

void gnb_application::instantiate_schedtrace()
{
  if (pimpl->o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config.tracer.schedtrace.enabled) {
    auto& schedtrace_cfg = pimpl->o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config.tracer.schedtrace;
    schedtrace::init_tracer(schedtrace_cfg.path,
                            std::chrono::milliseconds{schedtrace_cfg.flush_period_ms},
                            pimpl->app_timers,
                            pimpl->workers->get_trace_executor());
  }
}

void gnb_application::instantiate_gateways()
{
  // Create XN-C GWs. (TODO cleanup port and PPID args with factory)
  cu_cp_unit_config cp_unit_cfg = pimpl->o_cu_cp_app_unit->get_o_cu_cp_unit_config().cucp_cfg;
  for (const auto& gw_cfg : cp_unit_cfg.xnap_config.gateways) {
    sctp_network_gateway_config xnc_sctp_cfg = {};
    xnc_sctp_cfg.if_name                     = "XN-C";
    xnc_sctp_cfg.non_blocking_mode           = true;
    xnc_sctp_cfg.bind_addresses              = gw_cfg.bind_addrs;
    fill_sctp_network_gateway_config_socket_params(xnc_sctp_cfg, gw_cfg.sctp);
    xnc_sctp_cfg.bind_port = XNAP_PORT;
    xnc_sctp_cfg.ppid      = XNAP_PPID;
    xnc_sctp_gateway_config xnc_server_cfg({xnc_sctp_cfg,
                                            *pimpl->epoll_broker,
                                            pimpl->workers->get_cu_cp_executor_mapper().xnc_rx_executor(),
                                            pimpl->workers->get_cu_cp_executor_mapper().ctrl_executor(),
                                            *pimpl->cu_cp_dlt_pcaps.xnap});

    pimpl->xnc_gws.push_back(create_xnc_connection_gateway(xnc_server_cfg));
  }

  pimpl->f1c_gw = create_f1c_local_connector(f1c_local_connector_config{*pimpl->cu_cp_dlt_pcaps.f1ap});
  pimpl->e1_gw  = create_e1_local_connector(e1_local_connector_config{*pimpl->cu_cp_dlt_pcaps.e1ap});
}

void gnb_application::instantiate_manager_of_timers()
{
  // Create manager of timers for DU, CU-CP and CU-UP, which will be driven by the PHY slot ticks.
  pimpl->cu_timers = &pimpl->app_timers;
  std::unique_ptr<timer_manager> dummy_timers;
  if (pimpl->o_du_app_unit->get_o_du_high_unit_config().du_high_cfg.config.is_testmode_enabled()) {
    // In case test mode is enabled, we pass dummy timers to the upper layers.
    dummy_timers     = std::make_unique<timer_manager>(256);
    pimpl->cu_timers = dummy_timers.get();
  }
}

void gnb_application::instantiate_f1_u_instances()
{
  // Create F1-U TEID allocator (CU-UP)
  gtpu_allocator_creation_request cu_f1u_alloc_msg = {
      .max_nof_teids = pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config().cu_up_cfg.max_nof_ues * MAX_NOF_PDU_SESSIONS,
      .teid_release_linger_time = GTPU_DEFAULT_TEID_RELEASE_LINGER_TIME,
      .timers                   = *pimpl->cu_timers};
  pimpl->cu_f1u_teid_allocator = create_gtpu_allocator(cu_f1u_alloc_msg);

  // Create F1-U TEID allocator (DU)
  gtpu_allocator_creation_request du_f1u_alloc_msg = {.max_nof_teids            = MAX_NOF_DU_UES * MAX_NOF_DRBS,
                                                      .teid_release_linger_time = GTPU_DEFAULT_TEID_RELEASE_LINGER_TIME,
                                                      .timers = pimpl->time_ctrl->get_timer_manager()};
  pimpl->du_f1u_teid_allocator                     = create_gtpu_allocator(du_f1u_alloc_msg);

  // Create F1-U connector
  pimpl->f1u_conn = std::make_unique<f1u_local_connector>();
}

void gnb_application::instantiate_resource_usage_service()
{
  ocudulog::basic_logger& gnb_logger = ocudulog::fetch_basic_logger("GNB");

  // Create app-level resource usage service and metrics.
  pimpl->app_resource_usage_service =
      app_services::build_app_resource_usage_service(pimpl->metrics_notifier_forwarder,
                                                     pimpl->gnb_cfg.metrics_cfg.rusage_config,
                                                     gnb_logger,
                                                     pimpl->remote_server_gateway);

  for (auto& metric : pimpl->app_resource_usage_service.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }
}

void gnb_application::add_metrics_to_metrics_service()
{
  pimpl->buffer_pool_service->add_metrics_to_metrics_service(pimpl->metrics_configs,
                                                             pimpl->gnb_cfg.buffer_pool_config.metrics_config,
                                                             pimpl->metrics_notifier_forwarder,
                                                             pimpl->remote_server_gateway);
}

void gnb_application::instantiate_e2_ap_client_gateways()
{
  pimpl->e2_gw_du = create_e2_gateway_client(
      generate_e2_client_gateway_config(pimpl->o_du_app_unit->get_o_du_high_unit_config().e2_cfg.base_cfg,
                                        *pimpl->epoll_broker,
                                        pimpl->workers->get_du_high_executor_mapper().e2_rx_executor(),
                                        *pimpl->du_pcaps.e2ap,
                                        E2_DU_PPID));
  pimpl->e2_gw_cu_cp = create_e2_gateway_client(
      generate_e2_client_gateway_config(pimpl->o_cu_cp_app_unit->get_o_cu_cp_unit_config().e2_cfg.base_config,
                                        *pimpl->epoll_broker,
                                        pimpl->workers->get_cu_cp_executor_mapper().e2_rx_executor(),
                                        *pimpl->cu_cp_dlt_pcaps.e2ap,
                                        E2_CP_PPID));
  pimpl->e2_gw_cu_up = create_e2_gateway_client(
      generate_e2_client_gateway_config(pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config().e2_cfg.base_config,
                                        *pimpl->epoll_broker,
                                        pimpl->workers->get_cu_up_executor_mapper().e2_rx_executor(),
                                        *pimpl->cu_up_dlt_pcaps.e2ap,
                                        E2_UP_PPID));
}

void gnb_application::instantiate_units()
{
  // Create O-CU-CP dependencies.
  pimpl->o_cucp_deps.executor_mapper = &pimpl->workers->get_cu_cp_executor_mapper();
  pimpl->o_cucp_deps.timers          = pimpl->cu_timers;
  pimpl->o_cucp_deps.ngap_pcap       = pimpl->cu_cp_dlt_pcaps.ngap.get();
  pimpl->o_cucp_deps.broker          = pimpl->epoll_broker.get();
  for (auto& gw : pimpl->xnc_gws) {
    pimpl->o_cucp_deps.xnc_gws.push_back(gw.get());
  }
  pimpl->o_cucp_deps.metrics_notifier       = &pimpl->metrics_notifier_forwarder;
  pimpl->o_cucp_deps.e2_gw                  = pimpl->e2_gw_cu_cp.get();
  pimpl->o_cucp_deps.remote_metrics_gateway = pimpl->remote_server_gateway;

  // Create O-CU-CP.
  pimpl->o_cucp_unit = pimpl->o_cu_cp_app_unit->create_o_cu_cp(pimpl->o_cucp_deps);
  for (auto& metric : pimpl->o_cucp_unit.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }

  // Create O-CU-UP dependencies.
  pimpl->o_cuup_deps.workers = pimpl->workers.get();
  pimpl->o_cuup_deps.e1ap_conn_client.push_back(pimpl->e1_gw.get());
  pimpl->o_cuup_deps.f1u_teid_allocator     = pimpl->cu_f1u_teid_allocator.get();
  pimpl->o_cuup_deps.f1u_gateway            = pimpl->f1u_conn->get_f1u_cu_up_gateway();
  pimpl->o_cuup_deps.gtpu_pcap              = pimpl->cu_up_dlt_pcaps.n3.get();
  pimpl->o_cuup_deps.timers                 = pimpl->cu_timers;
  pimpl->o_cuup_deps.io_brk                 = pimpl->epoll_broker.get();
  pimpl->o_cuup_deps.e2_gw                  = pimpl->e2_gw_cu_up.get();
  pimpl->o_cuup_deps.metrics_notifier       = &pimpl->metrics_notifier_forwarder;
  pimpl->o_cuup_deps.remote_metrics_gateway = pimpl->remote_server_gateway;
  // Create O-CU-UP.
  pimpl->o_cuup_unit = pimpl->o_cu_up_app_unit->create_o_cu_up_unit(pimpl->o_cuup_deps);
  for (auto& metric : pimpl->o_cuup_unit.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }

  // Create O-DU dependencies.
  pimpl->o_du_deps.workers                = pimpl->workers.get();
  pimpl->o_du_deps.f1c_client_handler     = pimpl->f1c_gw.get();
  pimpl->o_du_deps.f1u_teid_allocator     = pimpl->du_f1u_teid_allocator.get();
  pimpl->o_du_deps.f1u_gw                 = pimpl->f1u_conn->get_f1u_du_gateway();
  pimpl->o_du_deps.timer_ctrl             = pimpl->time_ctrl.get();
  pimpl->o_du_deps.mac_p                  = pimpl->du_pcaps.mac.get();
  pimpl->o_du_deps.rlc_p                  = pimpl->du_pcaps.rlc.get();
  pimpl->o_du_deps.e2_client_handler      = pimpl->e2_gw_du.get();
  pimpl->o_du_deps.metrics_notifier       = &pimpl->metrics_notifier_forwarder;
  pimpl->o_du_deps.remote_metrics_gateway = pimpl->remote_server_gateway;
  pimpl->o_du_deps.fapi_logger            = &ocudulog::fetch_basic_logger("FAPI");
  // Create O-DU.
  pimpl->odu_unit = pimpl->o_du_app_unit->create_flexible_o_du_unit(pimpl->o_du_deps);
  for (auto& metric : pimpl->odu_unit.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }
}

void gnb_application::instantiate_metrics_manager()
{
  pimpl->metrics_mngr = std::make_unique<app_services::metrics_manager>(
      ocudulog::fetch_basic_logger("GNB"),
      pimpl->workers->get_metrics_executor(),
      pimpl->metrics_configs,
      pimpl->app_timers,
      std::chrono::milliseconds(pimpl->gnb_cfg.metrics_cfg.metrics_service_cfg.app_usage_report_period));

  // Connect the forwarder to the metrics manager.
  pimpl->metrics_notifier_forwarder.connect(*pimpl->metrics_mngr);
}

void gnb_application::instantiate_cmd_line_commands()
{
  pimpl->commands.reserve(pimpl->o_cucp_unit.commands.cmdline.commands.size() +
                          pimpl->odu_unit.commands.cmdline.commands.size());
  for (auto& cmd : pimpl->o_cucp_unit.commands.cmdline.commands) {
    pimpl->commands.push_back(std::move(cmd));
  }
  for (auto& cmd : pimpl->odu_unit.commands.cmdline.commands) {
    pimpl->commands.push_back(std::move(cmd));
  }

  // Add the metrics STDOUT command.
  if (std::unique_ptr<app_services::cmdline_command> cmd =
          app_services::create_stdout_metrics_app_command({{pimpl->odu_unit.commands.cmdline.metrics_subcommands},
                                                           {pimpl->o_cucp_unit.commands.cmdline.metrics_subcommands}},
                                                          pimpl->gnb_cfg.metrics_cfg.autostart_stdout_metrics)) {
    pimpl->commands.push_back(std::move(cmd));
  }
}

void gnb_application::instantiate_cmd_line_command_parser()
{
  // Create console helper object for commands and metrics printing.
  pimpl->command_parser = std::make_unique<app_services::cmdline_command_dispatcher>(
      *pimpl->epoll_broker, pimpl->workers->get_cmd_line_executor(), pimpl->commands);
}

void gnb_application::connect_e1ap_to_o_cu_cp()
{
  pimpl->e1_gw->attach_cu_cp(pimpl->o_cucp_unit.unit->get_cu_cp().get_e1_handler());
}

void gnb_application::connect_xnc_gateways_to_o_cu_cp()
{
  // Connect each XN-C gateway to O-CU-CP and start listening for new XN-C connection requests.
  for (auto& gw : pimpl->xnc_gws) {
    gw->attach_cu_cp(pimpl->o_cucp_unit.unit->get_cu_cp().get_xnc_handler());
  }
}
