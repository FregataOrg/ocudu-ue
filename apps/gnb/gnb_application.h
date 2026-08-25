// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/base_application/application.h"
#include <memory>

namespace ocudu {

/// \file
/// \brief Application of a co-located gNB with combined distributed unit (DU) and centralized unit (CU).
///
/// This application runs a gNB without the F1 connection between CU and DU and without the E1 connection
/// between the CU-CP and CU-UP going over a real SCTP connection. However, its does expose the N2 and N3 interface
/// to the AMF and UPF over the standard SCTP ports.
/// The app serves as an example for an all-integrated, small-cell-style gNB.
class gnb_application : public app_services::application
{
public:
  gnb_application();

  ~gnb_application() override;

  // See interface for documentation.
  void start() override;

  // See interface for documentation.
  void wait_running() override;

  // See interface for documentation.
  void stop() override;

private:
  // See interface for documentation.
  app_services::base_application& base_app() override;

  // See interface for documentation.
  void configure_cli() override;

  // See interface for documentation.
  void instantiate_application_units() override;

  // See interface for documentation.
  void autoderive_configuration() override;

  // See interface for documentation.
  bool is_dry_run_enabled() const override;

  // See interface for documentation.
  void check_json_metrics_and_remote_control_configuration() override;

  // See interface for documentation.
  void validate_configuration() override;

  // See interface for documentation.
  void set_up_logging() override;

  // See interface for documentation.
  void check_metrics() override;

  // See interface for documentation.
  void fill_input_configuration_yaml(YAML::Node& node) override;

  // See interface for documentation.
  void log_input_configuration() override;

  // See interface for documentation.
  void enable_app_tracer() override;

  // See interface for documentation.
  void instantiate_dpdk_eal(char** argv) override;

  // See interface for documentation.
  void instantiate_buffer_pool_service() override;

  // See interface for documentation.
  void cpu_features() override;

  // See interface for documentation.
  void instantiate_remote_control_server() override;

  // See interface for documentation.
  void instantiate_executor_metrics_service() override;

  // See interface for documentation.
  void instantiate_worker_manager() override;

  // See interface for documentation.
  void instantiate_io_broker() override;

  // See interface for documentation.
  void instantiate_timer_source() override;

  // See interface for documentation.
  void instantiate_layer_specific_pcaps() override;

  // See interface for documentation.
  void instantiate_schedtrace() override;

  // See interface for documentation.
  void instantiate_gateways() override;

  // See interface for documentation.
  void instantiate_manager_of_timers() override;

  // See interface for documentation.
  void instantiate_f1_u_instances() override;

  // See interface for documentation.
  void instantiate_resource_usage_service() override;

  // See interface for documentation.
  void add_metrics_to_metrics_service() override;

  // See interface for documentation.
  void instantiate_e2_ap_client_gateways() override;

  // See interface for documentation.
  void instantiate_units() override;

  // See interface for documentation.
  void instantiate_metrics_manager() override;

  // See interface for documentation.
  void instantiate_cmd_line_commands() override;

  // See interface for documentation.
  void instantiate_cmd_line_command_parser() override;

  // See interface for documentation.
  void connect_e1ap_to_o_cu_cp() override;

  // See interface for documentation.
  void connect_xnc_gateways_to_o_cu_cp() override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl;
};

} // namespace ocudu
