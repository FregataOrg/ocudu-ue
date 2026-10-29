// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/fapi/p5/p5_messages.h"
#include "ocudu/fapi_adaptor/phy_capability_store.h"
#include "ocudu/mac/phy_cell_operation_controller.h"
#include "ocudu/ocudulog/logger.h"

namespace ocudu {

class task_executor;
class timer_manager;

namespace fapi {
class p5_requests_gateway;
} // namespace fapi

namespace fapi_adaptor {

struct p5_transaction_outcome_manager;
class operation_controller;

/// MAC-FAPI P5 fastpath cell operation controller implementation configuration.
struct mac_fapi_p5_fastpath_cell_operation_controller_impl_config {
  bool                     is_rt_mode_enabled;
  fapi::cell_configuration cell_cfg;
  /// Precoding table that the configuration installs in the physical layer.
  fapi::precoding_matrix_table pm_table;
};

/// MAC-FAPI P5 fastpath cell operation controller implementation dependencies.
struct mac_fapi_p5_fastpath_cell_operation_controller_impl_dependencies {
  ocudulog::basic_logger& logger;
  /// Store that holds the capabilities reported in the PARAM.response.
  const phy_capability_store&     caps_store;
  fapi::p5_requests_gateway&      p5_gateway;
  p5_transaction_outcome_manager& transaction_manager;
  timer_manager&                  timers;
  task_executor&                  fapi_ctrl_executor;
  task_executor&                  mac_ctrl_executor;
};

/// MAC-FAPI P5 cell operation controller implementation.
class mac_fapi_p5_fastpath_cell_operation_controller_impl : public phy_cell_operation_controller
{
  /// [[Implementation defined]] Timeout for the FAPI configuration messages.
  static constexpr std::chrono::milliseconds TIMEOUT_IN_MILLISECONDS{5000};

public:
  mac_fapi_p5_fastpath_cell_operation_controller_impl(
      const mac_fapi_p5_fastpath_cell_operation_controller_impl_config&       config,
      const mac_fapi_p5_fastpath_cell_operation_controller_impl_dependencies& dependencies);

  // See interface for documentation.
  async_task<bool> configure() override;

  // See interface for documentation.
  const phy_cell_capabilities& get_capabilities() const override { return caps_store.get(); }

  // See interface for documentation.
  async_task<bool> start() override;

  // See interface for documentation.
  async_task<bool> stop() override;

private:
  const bool                         is_rt_mode_enabled;
  const fapi::cell_configuration     cell_cfg;
  const fapi::precoding_matrix_table pm_table;
  const phy_capability_store&        caps_store;
  ocudulog::basic_logger&            logger;
  fapi::p5_requests_gateway&         p5_gateway;
  p5_transaction_outcome_manager&    transaction_manager;
  timer_manager&                     timers;
  task_executor&                     fapi_ctrl_executor;
  task_executor&                     mac_ctrl_executor;
};

} // namespace fapi_adaptor
} // namespace ocudu
