// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/fapi/p5/p5_messages.h"
#include "ocudu/support/async/async_task.h"
#include "ocudu/support/async/protocol_transaction_manager.h"

namespace ocudu {

namespace fapi {
class p5_requests_gateway;
} // namespace fapi

namespace fapi_adaptor {

struct p5_transaction_outcome_manager;

/// MAC-FAPI start procedure configuration.
struct mac_fapi_start_cell_procedure_config {
  bool                      is_rt_mode_enabled;
  std::chrono::milliseconds timeout;
};

/// MAC-FAPI start procedure dependencies.
struct mac_fapi_start_cell_procedure_dependencies {
  ocudulog::basic_logger&         logger;
  fapi::p5_requests_gateway&      p5_gateway;
  p5_transaction_outcome_manager& transaction_manager;
  task_executor&                  mac_ctrl_executor;
  task_executor&                  fapi_ctrl_executor;
  timer_manager&                  timers;
};

/// \brief Procedure that moves the cell from the configured state to the running state.
///
/// When the L1 processing is requested to start, the procedure performs the following steps in order:
///   - Generate and send the START.request FAPI message.
///   - Wait for the SLOT.indication message or until a timeout occurs.
///
/// The cell must have been configured first, as per SCF-222 Section 2.1.1.3.
class mac_fapi_start_cell_procedure
{
public:
  mac_fapi_start_cell_procedure(const mac_fapi_start_cell_procedure_config&       config,
                                const mac_fapi_start_cell_procedure_dependencies& dependencies);

  void operator()(coro_context<async_task<bool>>& ctx);

private:
  /// Handles the start transaction result. Returns true on success, otherwise false.
  bool handle_start_transaction_result();

  const bool                                  is_rt_mode_enabled;
  const fapi::start_request                   start_req;
  const std::chrono::milliseconds             timeout;
  ocudulog::basic_logger&                     logger;
  fapi::p5_requests_gateway&                  p5_gateway;
  p5_transaction_outcome_manager&             transaction_manager;
  task_executor&                              mac_ctrl_executor;
  task_executor&                              fapi_ctrl_executor;
  timer_manager&                              timers;
  protocol_transaction_outcome_observer<bool> transaction_start;
};

} // namespace fapi_adaptor
} // namespace ocudu
