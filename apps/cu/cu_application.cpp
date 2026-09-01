// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cu_application.h"
#include "apps/cu/cu_appconfig.h"
#include "apps/cu/cu_appconfig_cli11_schema.h"
#include "apps/cu/cu_appconfig_validator.h"
#include "apps/cu/cu_appconfig_yaml_writer.h"
#include "apps/helpers/e2/e2_config_translators.h"
#include "apps/helpers/f1/f1_gateway_helpers.h"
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
#include "apps/units/o_cu_cp/o_cu_cp_application_unit.h"
#include "apps/units/o_cu_cp/pcap_factory.h"
#include "apps/units/o_cu_up/o_cu_up_application_unit_impl.h"
#include "apps/units/o_cu_up/pcap_factory.h"
#include "ocudu/cu_cp/cu_cp_operation_controller.h"
#include "ocudu/e1ap/gateways/e1_local_connector_factory.h"
#include "ocudu/e2/gateways/e2_network_client_factory.h"
#include "ocudu/gateways/sctp_network_gateway.h"
#include "ocudu/gtpu/gtpu_demux_factory.h"
#include "ocudu/gtpu/gtpu_teid_pool_factory.h"
#include "ocudu/support/io/io_broker_factory.h"
#include "ocudu/support/io/io_timer_source.h"
#include "ocudu/xnap/gateways/xnc_network_gateway_factory.h"
#include <string_view>

using namespace ocudu;

/// \brief Private implementation of \ref cu_application.
///
/// Every field below is the class-member equivalent of a local variable that used to live in gnb.cpp's main().
/// Field declaration order intentionally mirrors that local-variable declaration order: members are destroyed in
/// reverse declaration order, exactly like locals going out of scope at the end of main() used to be, and that
/// order is what makes shutdown (gateways before workers, PCAPs after the units that write to them, ...) correct.
struct cu_application::impl {
  static constexpr std::string_view app_name = "CU";

  app_services::base_application base_app{app_name, "OCUDU CU application"};

  cu_appconfig cu_cfg;

  std::unique_ptr<o_cu_cp_application_unit> o_cu_cp_app_unit;
  std::unique_ptr<o_cu_up_application_unit> o_cu_up_app_unit;

  std::unique_ptr<app_services::buffer_pool_manager> buffer_pool_service;

  // Create manager of timers for CU-CP and CU-UP, which will be driven by the system timer slot ticks.
  timer_manager app_timers{256};

  app_services::metrics_notifier_proxy_impl metrics_notifier_forwarder;

  std::unique_ptr<app_services::remote_server> remote_control_server;
  app_services::remote_server_metrics_gateway* remote_server_gateway;

  app_services::executor_metrics_service_and_metrics exec_metrics_service;
  std::vector<app_services::metrics_config>          metrics_configs;

  std::unique_ptr<worker_manager> workers;

  std::unique_ptr<io_broker> epoll_broker;

  std::optional<io_timer_source> time_source;

  o_cu_cp_dlt_pcaps cu_cp_dlt_pcaps;
  o_cu_up_dlt_pcaps cu_up_dlt_pcaps;

  std::vector<std::unique_ptr<ocucp::xnc_connection_gateway>> xnc_gws;

  std::unique_ptr<ocucp::f1c_connection_server> cu_f1c_gw;

  std::unique_ptr<gtpu_teid_pool> cu_f1u_teid_allocator;

  gtpu_gateway_maps f1u_gw_maps;

  std::unique_ptr<f1u_cu_up_udp_gateway> cu_f1u_conn;

  std::unique_ptr<e1_local_connector> e1_gw;

  std::unique_ptr<e2_connection_client> e2_gw_cu_cp;
  std::unique_ptr<e2_connection_client> e2_gw_cu_up;

  app_services::app_resource_usage_service app_resource_usage_service;

  o_cu_cp_unit_dependencies o_cucp_deps;
  o_cu_cp_unit              o_cucp_unit;
  o_cu_up_unit_dependencies o_cuup_deps;
  o_cu_up_unit              o_cuup_unit;

  std::unique_ptr<app_services::metrics_manager> metrics_mngr;

  std::unique_ptr<app_services::cmdline_command_dispatcher> command_parser;

  void autoderive_cu_up_parameters_after_parsing()
  {
    o_cu_up_unit_config&     o_cu_up_cfg = o_cu_up_app_unit->get_o_cu_up_unit_config();
    const cu_cp_unit_config& cu_cp_cfg   = o_cu_cp_app_unit->get_o_cu_cp_unit_config().cucp_cfg;

    // If no UPF is configured, we set the UPF configuration from the CU-CP AMF configuration.
    if (o_cu_up_cfg.cu_up_cfg.ngu_cfg.ngu_socket_cfg.empty()) {
      cu_up_unit_ngu_socket_config sock_cfg;
      // If multiple AMF addresses are configured for SCTP multihoming, we use first address from the list.
      sock_cfg.bind_addr = cu_cp_cfg.amf_config.amf.bind_addrs[0];
      o_cu_up_cfg.cu_up_cfg.ngu_cfg.ngu_socket_cfg.push_back(sock_cfg);
    }
    // If no F1-U socket configuration is derived, we set a default configuration.
    if (cu_cfg.f1u_cfg.f1u_socket_cfg.empty()) {
      f1u_socket_appconfig sock_cfg;
      cu_cfg.f1u_cfg.f1u_socket_cfg.push_back(sock_cfg);
    }
    // If no PLMN list is configured, derive it from the CU-CP supported TAs.
    if (o_cu_up_cfg.cu_up_cfg.plmn_list.empty()) {
      for (const auto& ta : cu_cp_cfg.amf_config.amf.supported_tas) {
        for (const auto& plmn_item : ta.plmn_list) {
          if (std::find(o_cu_up_cfg.cu_up_cfg.plmn_list.begin(),
                        o_cu_up_cfg.cu_up_cfg.plmn_list.end(),
                        plmn_item.plmn_id) == o_cu_up_cfg.cu_up_cfg.plmn_list.end()) {
            o_cu_up_cfg.cu_up_cfg.plmn_list.push_back(plmn_item.plmn_id);
          }
        }
      }
    }
  }

  /// Registers the common/unit loggers.
  void register_app_logs()
  {
    const logger_appconfig& log_cfg = cu_cfg.log_cfg;

    static const std::array<const std::string, 6> lib_channel_ids = {
        "ALL", "SCTP-GW", "IO-EPOLL", "UDP-GW", "PCAP", "ASN1"};

    base_app.register_common_app_logs(
        log_cfg, "CU", lib_channel_ids, cu_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg);

    // Register units logs.
    o_cu_cp_app_unit->on_loggers_registration();
    o_cu_up_app_unit->on_loggers_registration();
  }

  void fill_cu_worker_manager_config(worker_manager_config& config)
  {
    config.nof_main_pool_threads     = cu_cfg.expert_execution_cfg.threads.main_pool.nof_threads;
    config.main_pool_task_queue_size = cu_cfg.expert_execution_cfg.threads.main_pool.task_queue_size;
    config.main_pool_backoff_period =
        std::chrono::microseconds{cu_cfg.expert_execution_cfg.threads.main_pool.backoff_period};
    config.main_pool_affinity_cfg = cu_cfg.expert_execution_cfg.affinities.main_pool_cpu_cfg;
  }
};

cu_application::cu_application() :
  application("OCUDU 5G CU configuration", "cu", application_capabilities{.has_cgroups = true}),
  pimpl(std::make_unique<impl>())
{
}

cu_application::~cu_application() {}

void cu_application::start()
{
  ocudulog::basic_logger& cu_logger  = ocudulog::fetch_basic_logger("CU");
  ocucp::o_cu_cp&         o_cucp_obj = *pimpl->o_cucp_unit.unit;
  ocuup::o_cu_up&         o_cuup_obj = *pimpl->o_cuup_unit.unit;

  // Start O-CU-CP.
  cu_logger.info("Starting CU-CP...");
  o_cucp_obj.get_operation_controller().start();
  cu_logger.info("CU-CP started successfully");

  // Check connection to AMF.
  if (not o_cucp_obj.get_cu_cp().get_ng_handler().amfs_are_connected()) {
    report_error("CU-CP failed to connect to AMF");
  }

  // Configure the remote commands and start the service.
  if (pimpl->remote_control_server) {
    pimpl->remote_control_server->get_operation_controller().start();
  }

  // Connect F1-C to O-CU-CP and start listening for new F1-C connection requests.
  pimpl->cu_f1c_gw->attach_cu_cp(o_cucp_obj.get_cu_cp().get_f1c_handler());

  // Start O-CU-UP.
  o_cuup_obj.get_operation_controller().start();

  // Start metrics manager.
  pimpl->metrics_mngr->start();
}

void cu_application::wait_running()
{
  auto exec_metrics_session =
      pimpl->exec_metrics_service.service
          ? pimpl->exec_metrics_service.service->create_session(pimpl->workers->get_metrics_executor())
          : app_services::app_executor_metrics_service::create_dummy_session();

  pimpl->base_app.run_until_stopped(pimpl->cu_cfg.log_cfg.filename,
                                    ocudulog::fetch_basic_logger("CU"),
                                    pimpl->cu_cfg.log_cfg.all_level,
                                    pimpl->cu_cfg.log_cfg.flush_app_banner);
}

void cu_application::stop()
{
  ocudulog::basic_logger& cu_logger  = ocudulog::fetch_basic_logger("CU");
  ocucp::o_cu_cp&         o_cucp_obj = *pimpl->o_cucp_unit.unit;
  ocuup::o_cu_up&         o_cuup_obj = *pimpl->o_cuup_unit.unit;

  // Stop metrics manager.
  pimpl->metrics_mngr->stop();

  // Stop remote control server.
  if (pimpl->remote_control_server) {
    pimpl->remote_control_server->get_operation_controller().stop();
  }

  // Stop O-CU-UP activity.
  o_cuup_obj.get_operation_controller().stop();

  // Stop O-CU-CP activity.
  o_cucp_obj.get_operation_controller().stop();

  // Stop gateway SCTP servers.
  pimpl->cu_f1c_gw->stop();
  pimpl->e1_gw->stop();
  // Xn-C gateway is stopped by Xn-C connection manager.

  // The layer-specific PCAPs are closed and flushed by their own destructors when this application object is destroyed.
  cu_logger.info("Closing PCAP files...");
}

app_services::base_application& cu_application::base_app()
{
  return pimpl->base_app;
}

void cu_application::configure_cli()
{
  // Configure CLI11 with the CU application configuration schema.
  // cu_appconfig cu_cfg;
  configure_cli11_with_cu_appconfig_schema(pimpl->base_app.cli(), pimpl->cu_cfg);
}

void cu_application::instantiate_application_units()
{
  pimpl->o_cu_cp_app_unit = create_o_cu_cp_application_unit("cu");
  pimpl->o_cu_cp_app_unit->on_parsing_configuration_registration(pimpl->base_app.cli());

  pimpl->o_cu_up_app_unit = create_o_cu_up_application_unit("cu");
  pimpl->o_cu_up_app_unit->on_parsing_configuration_registration(pimpl->base_app.cli());
}

void cu_application::autoderive_configuration()
{
  pimpl->o_cu_cp_app_unit->on_configuration_parameters_autoderivation(pimpl->base_app.cli());
  pimpl->o_cu_up_app_unit->on_configuration_parameters_autoderivation(pimpl->base_app.cli());

  pimpl->autoderive_cu_up_parameters_after_parsing();
}

bool cu_application::is_dry_run_enabled() const
{
  return pimpl->cu_cfg.enable_dryrun;
}

void cu_application::check_json_metrics_and_remote_control_configuration()
{
  if (pimpl->cu_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg.enable_json_metrics &&
      !pimpl->cu_cfg.remote_control_config.enabled) {
    fmt::println("NOTE: No JSON metrics will be generated as the remote server is disabled");
  }
}

void cu_application::validate_configuration()
{
  // Check the modified configuration.
  if (!validate_cu_appconfig(pimpl->cu_cfg) || !pimpl->o_cu_cp_app_unit->on_configuration_validation() ||
      !pimpl->o_cu_up_app_unit->on_configuration_validation(!pimpl->cu_cfg.trace_cfg.filename.empty())) {
    report_error("Invalid configuration detected.\n");
  }
}

void cu_application::set_up_logging()
{
  application::set_up_logging(pimpl->cu_cfg.log_cfg.filename);
  pimpl->register_app_logs();
}

void cu_application::check_metrics()
{
  bool metrics_enabled = pimpl->o_cu_cp_app_unit->are_metrics_enabled() ||
                         pimpl->o_cu_up_app_unit->are_metrics_enabled() ||
                         pimpl->cu_cfg.metrics_cfg.rusage_config.enable_app_usage;

  application::check_metrics(metrics_enabled,
                             pimpl->cu_cfg.metrics_cfg.rusage_config.metrics_consumers_cfg.enabled(),
                             ocudulog::fetch_basic_logger("CU"));
}

void cu_application::fill_input_configuration_yaml(YAML::Node& node)
{
  fill_cu_appconfig_in_yaml_schema(node, pimpl->cu_cfg);
  pimpl->o_cu_cp_app_unit->dump_config(node);
  pimpl->o_cu_up_app_unit->dump_config(node);
}

void cu_application::log_input_configuration()
{
  application::log_input_configuration("CU");
}

void cu_application::enable_app_tracer()
{
  application::enable_app_tracer(pimpl->cu_cfg.trace_cfg.filename,
                                 pimpl->cu_cfg.trace_cfg.max_tracing_events_per_file,
                                 pimpl->cu_cfg.trace_cfg.nof_tracing_events_before_severe,
                                 ocudulog::fetch_basic_logger("CU"));
}

void cu_application::configure_cgroups()
{
  // TODO:
}

void cu_application::instantiate_buffer_pool_service()
{
  // Setup size of byte buffer pool.
  pimpl->buffer_pool_service = std::make_unique<app_services::buffer_pool_manager>(pimpl->cu_cfg.buffer_pool_config);
}

void cu_application::cpu_features()
{
  application::cpu_features(ocudulog::fetch_basic_logger("CU"));
}

void cu_application::instantiate_remote_control_server()
{
  pimpl->remote_control_server = app_services::create_remote_server(pimpl->cu_cfg.remote_control_config);
  pimpl->remote_server_gateway =
      pimpl->remote_control_server ? pimpl->remote_control_server->get_metrics_gateway() : nullptr;
}

void cu_application::instantiate_executor_metrics_service()
{
  pimpl->exec_metrics_service = build_executor_metrics_service(pimpl->metrics_notifier_forwarder,
                                                               pimpl->app_timers,
                                                               pimpl->cu_cfg.metrics_cfg.executors_metrics_cfg,
                                                               pimpl->remote_server_gateway);
  pimpl->metrics_configs      = std::move(pimpl->exec_metrics_service.metrics);
}

void cu_application::instantiate_worker_manager()
{
  worker_manager_config worker_manager_cfg;
  pimpl->fill_cu_worker_manager_config(worker_manager_cfg);
  pimpl->o_cu_cp_app_unit->fill_worker_manager_config(worker_manager_cfg);
  pimpl->o_cu_up_app_unit->fill_worker_manager_config(worker_manager_cfg);
  worker_manager_cfg.app_timers                    = &pimpl->app_timers;
  worker_manager_cfg.exec_metrics_channel_registry = pimpl->exec_metrics_service.channel_registry;
  pimpl->workers                                   = std::make_unique<worker_manager>(worker_manager_cfg);
}

void cu_application::instantiate_io_broker()
{
  const auto&      main_pool_cpu_mask = pimpl->cu_cfg.expert_execution_cfg.affinities.main_pool_cpu_cfg.mask;
  io_broker_config io_broker_cfg(os_thread_realtime_priority::min() + 5, main_pool_cpu_mask);
  pimpl->epoll_broker = create_io_broker(io_broker_type::epoll, io_broker_cfg);
}

void cu_application::instantiate_timer_source()
{
  pimpl->time_source.emplace(pimpl->app_timers,
                             *pimpl->epoll_broker,
                             pimpl->workers->get_timer_source_executor(),
                             std::chrono::milliseconds{1});
}

void cu_application::instantiate_layer_specific_pcaps()
{
  pimpl->cu_cp_dlt_pcaps = create_o_cu_cp_dlt_pcap(pimpl->o_cu_cp_app_unit->get_o_cu_cp_unit_config(),
                                                   pimpl->workers->get_cu_cp_pcap_executors(),
                                                   pimpl->base_app.cleanup_dispatcher());
  pimpl->cu_up_dlt_pcaps = create_o_cu_up_dlt_pcaps(pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config(),
                                                    pimpl->workers->get_cu_up_pcap_executors(),
                                                    pimpl->base_app.cleanup_dispatcher());
}

void cu_application::instantiate_gateways()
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

  pimpl->cu_f1c_gw = create_f1c_gateway_server(
      f1c_gateway_config{
          .bind_addrs = pimpl->cu_cfg.f1ap_cfg.bind_addrs, .sctp_cfg = pimpl->cu_cfg.f1ap_cfg.sctp, .if_name = "F1-C"},
      f1c_gateway_dependencies{.broker         = *pimpl->epoll_broker,
                               .io_rx_executor = pimpl->workers->get_cu_cp_executor_mapper().f1c_rx_executor(),
                               .ctrl_exec      = pimpl->workers->get_cu_cp_executor_mapper().ctrl_executor(),
                               .pcap           = *pimpl->cu_cp_dlt_pcaps.f1ap});

  // Create F1-U GW.

  // Create F1-U TEID allocator (CU-UP)
  gtpu_allocator_creation_request cu_f1u_alloc_msg = {
      .max_nof_teids = pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config().cu_up_cfg.max_nof_ues * MAX_NOF_PDU_SESSIONS,
      .teid_release_linger_time = GTPU_DEFAULT_TEID_RELEASE_LINGER_TIME,
      .timers                   = pimpl->app_timers};
  pimpl->cu_f1u_teid_allocator = create_gtpu_allocator(cu_f1u_alloc_msg);

  // > Create GTP-U Demux.
  gtpu_demux_creation_request cu_f1u_gtpu_msg   = {};
  cu_f1u_gtpu_msg.cfg.name                      = "CU-NR-U-DEMUX";
  cu_f1u_gtpu_msg.cfg.warn_on_drop              = true;
  cu_f1u_gtpu_msg.teid_linger_checker           = pimpl->cu_f1u_teid_allocator.get();
  cu_f1u_gtpu_msg.gtpu_pcap                     = pimpl->cu_up_dlt_pcaps.f1u.get();
  std::unique_ptr<gtpu_demux> cu_f1u_gtpu_demux = create_gtpu_demux(cu_f1u_gtpu_msg);

  // > Create UDP gateway(s).
  for (const f1u_socket_appconfig& sock_cfg : pimpl->cu_cfg.f1u_cfg.f1u_socket_cfg) {
    std::unique_ptr<gtpu_gateway> cu_f1u_gw = create_f1u_gtpu_gateway(
        f1u_gateway_config{.sock_cfg     = sock_cfg,
                           .sockets_cfg  = pimpl->cu_cfg.f1u_cfg,
                           .if_name      = "CU-F1-U",
                           .warn_on_drop = pimpl->o_cu_up_app_unit->get_o_cu_up_unit_config().cu_up_cfg.warn_on_drop},
        f1u_gateway_dependencies{.broker         = *pimpl->epoll_broker,
                                 .io_tx_executor = pimpl->workers->get_cu_up_executor_mapper().io_ul_executor(),
                                 .io_rx_executor = pimpl->workers->get_cu_up_executor_mapper().f1u_rx_executor()});
    pimpl->f1u_gw_maps.add_gtpu_gateway(sock_cfg.sst, sock_cfg.sd, sock_cfg.five_qi, std::move(cu_f1u_gw));
  }

  pimpl->cu_f1u_conn =
      create_f1u_cu_up_split_gateway(f1u_cu_up_split_gateway_config{.gw_maps   = pimpl->f1u_gw_maps,
                                                                    .demux     = *cu_f1u_gtpu_demux,
                                                                    .pcap      = *pimpl->cu_up_dlt_pcaps.f1u,
                                                                    .peer_port = pimpl->cu_cfg.f1u_cfg.peer_port},
                                     f1u_cu_up_split_gateway_dependencies{});

  // Create E1AP local connector
  pimpl->e1_gw = create_e1_local_connector(e1_local_connector_config{*pimpl->cu_up_dlt_pcaps.e1ap});

  // Instantiate E2AP client gateway.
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

void cu_application::instantiate_resource_usage_service()
{
  ocudulog::basic_logger& cu_logger = ocudulog::fetch_basic_logger("CU");

  pimpl->app_resource_usage_service =
      app_services::build_app_resource_usage_service(pimpl->metrics_notifier_forwarder,
                                                     pimpl->cu_cfg.metrics_cfg.rusage_config,
                                                     cu_logger,
                                                     pimpl->remote_server_gateway);
}

void cu_application::add_metrics_to_metrics_service()
{
  for (auto& metric : pimpl->app_resource_usage_service.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }

  pimpl->buffer_pool_service->add_metrics_to_metrics_service(pimpl->metrics_configs,
                                                             pimpl->cu_cfg.buffer_pool_config.metrics_config,
                                                             pimpl->metrics_notifier_forwarder,
                                                             pimpl->remote_server_gateway);
}

void cu_application::instantiate_units()
{
  // Create O-CU-CP dependencies.
  pimpl->o_cucp_deps.executor_mapper = &pimpl->workers->get_cu_cp_executor_mapper();
  pimpl->o_cucp_deps.timers          = &pimpl->app_timers;
  pimpl->o_cucp_deps.ngap_pcap       = pimpl->cu_cp_dlt_pcaps.ngap.get();
  pimpl->o_cucp_deps.broker          = pimpl->epoll_broker.get();
  for (auto& gw : pimpl->xnc_gws) {
    pimpl->o_cucp_deps.xnc_gws.push_back(gw.get());
  }
  pimpl->o_cucp_deps.e2_gw                  = pimpl->e2_gw_cu_cp.get();
  pimpl->o_cucp_deps.metrics_notifier       = &pimpl->metrics_notifier_forwarder;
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
  pimpl->o_cuup_deps.f1u_gateway            = pimpl->cu_f1u_conn.get();
  pimpl->o_cuup_deps.gtpu_pcap              = pimpl->cu_up_dlt_pcaps.n3.get();
  pimpl->o_cuup_deps.timers                 = &pimpl->app_timers;
  pimpl->o_cuup_deps.io_brk                 = pimpl->epoll_broker.get();
  pimpl->o_cuup_deps.e2_gw                  = pimpl->e2_gw_cu_up.get();
  pimpl->o_cuup_deps.metrics_notifier       = &pimpl->metrics_notifier_forwarder;
  pimpl->o_cuup_deps.remote_metrics_gateway = pimpl->remote_server_gateway;

  // Create O-CU-UP.
  pimpl->o_cuup_unit = pimpl->o_cu_up_app_unit->create_o_cu_up_unit(pimpl->o_cuup_deps);
  for (auto& metric : pimpl->o_cuup_unit.metrics) {
    pimpl->metrics_configs.push_back(std::move(metric));
  }
}

void cu_application::instantiate_metrics_manager()
{
  pimpl->metrics_mngr = std::make_unique<app_services::metrics_manager>(
      ocudulog::fetch_basic_logger("CU"),
      pimpl->workers->get_metrics_executor(),
      pimpl->metrics_configs,
      pimpl->app_timers,
      std::chrono::milliseconds(pimpl->cu_cfg.metrics_cfg.metrics_service_cfg.app_usage_report_period));

  // Connect the forwarder to the metrics manager.
  pimpl->metrics_notifier_forwarder.connect(*pimpl->metrics_mngr);
}

void cu_application::instantiate_cmd_line_commands()
{
  if (std::unique_ptr<app_services::cmdline_command> cmd = app_services::create_stdout_metrics_app_command(
          {{pimpl->o_cucp_unit.commands.cmdline.metrics_subcommands}}, false)) {
    pimpl->o_cucp_unit.commands.cmdline.commands.push_back(std::move(cmd));
  }
}

void cu_application::instantiate_cmd_line_command_parser()
{
  pimpl->command_parser = std::make_unique<app_services::cmdline_command_dispatcher>(
      *pimpl->epoll_broker, pimpl->workers->get_cmd_line_executor(), pimpl->o_cucp_unit.commands.cmdline.commands);
}

void cu_application::connect_e1ap_to_o_cu_cp()
{
  ocucp::o_cu_cp& o_cucp_obj = *pimpl->o_cucp_unit.unit;

  // Connect E1AP to O-CU-CP.
  pimpl->e1_gw->attach_cu_cp(o_cucp_obj.get_cu_cp().get_e1_handler());
}

void cu_application::connect_xnc_gateways_to_o_cu_cp()
{
  ocucp::o_cu_cp& o_cucp_obj = *pimpl->o_cucp_unit.unit;

  // Connect each XN-C gateway to O-CU-CP and start listening for new XN-C connection requests.
  for (auto& gw : pimpl->xnc_gws) {
    gw->attach_cu_cp(o_cucp_obj.get_cu_cp().get_xnc_handler());
  }
}
