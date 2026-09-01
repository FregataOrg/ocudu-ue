// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/base_application/application.h"
#include <memory>

namespace ocudu {

/// \file
/// \brief Application of a Central Unit (CU) with combined CU control-plane (CU-CP) and CU user-plane (CU-UP).
///
/// This application runs a CU without the E1 connection between the CU-CP and CU-UP going over a real SCTP
/// connection. However, its does expose the F1, N2 and N3 interface to the DU, AMF and UPF over the standard
/// UDP/SCTP ports.
///
/// The app serves as an example for an all-integrated CU.
class cu_application : public app_services::application
{
public:
  cu_application();

  ~cu_application() override;

  // See interface for documentation.
  void start() override;

  // See interface for documentation.
  void wait_running() override;

  // See interface for documentation.
  void stop() override;

private:
  // See interface for documentation.
  app_services::base_application& base_app() override;

  void configure_cli() override;

  void instantiate_application_units() override;

  void autoderive_configuration() override;

  bool is_dry_run_enabled() const override;

  void check_json_metrics_and_remote_control_configuration() override;

  void validate_configuration() override;

  void set_up_logging() override;

  void check_metrics() override;

  void fill_input_configuration_yaml(YAML::Node& node) override;

  void log_input_configuration() override;

  void enable_app_tracer() override;

  void configure_cgroups() override;

  void instantiate_buffer_pool_service() override;

  void cpu_features() override;

  void instantiate_remote_control_server() override;

  void instantiate_executor_metrics_service() override;

  void instantiate_worker_manager() override;

  void instantiate_io_broker() override;

  void instantiate_timer_source() override;

  void instantiate_layer_specific_pcaps() override;

  void instantiate_gateways() override;

  void instantiate_resource_usage_service() override;

  void add_metrics_to_metrics_service() override;

  void instantiate_units() override;

  void instantiate_metrics_manager() override;

  void instantiate_cmd_line_commands() override;

  void instantiate_cmd_line_command_parser() override;

  void connect_e1ap_to_o_cu_cp() override;

  void connect_xnc_gateways_to_o_cu_cp() override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl;
};

} // namespace ocudu
