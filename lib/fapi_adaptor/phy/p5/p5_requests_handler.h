// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/fapi/common/error_indication.h"
#include "ocudu/fapi/p5/p5_messages.h"
#include "ocudu/fapi/p5/p5_requests_gateway.h"
#include "ocudu/fapi_adaptor/p5_compat/p5_cell_state_machine.h"
#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <memory>

namespace ocudu {
class task_executor;

class upper_phy_operation_controller;

namespace fapi {
class p5_responses_notifier;
class error_indication_notifier;
} // namespace fapi

namespace fapi_adaptor {

struct phy_fapi_p5_sector_fastpath_adaptor_config;
struct phy_fapi_p5_sector_fastpath_adaptor_dependencies;

/// \brief FAPI P5 requests handler.
///
/// Processes the incoming FAPI P5 request messages (PARAM.request, CONFIG.request, START.request and STOP.request) on
/// behalf of the upper physical layer.
///
/// The upper physical layer implements neither the P5 cell state machine nor the capability exchange. The handler
/// holds both, so that the layer 2 observes the message exchanges that SCF-222 Section 2.1 defines. It reports the
/// capabilities given in its configuration, admits each request against the cell state, configures the precoding
/// table that a CONFIG.request carries, and dispatches the start and stop to the operation controller.
class p5_requests_handler : public fapi::p5_requests_gateway
{
public:
  p5_requests_handler(const phy_fapi_p5_sector_fastpath_adaptor_config&       config,
                      const phy_fapi_p5_sector_fastpath_adaptor_dependencies& dependencies);

  ~p5_requests_handler() override;

  // See interface for documentation.
  void send_param_request(const fapi::param_request& msg) override;

  // See interface for documentation.
  void send_config_request(const fapi::config_request& msg) override;

  // See interface for documentation.
  void send_start_request(const fapi::start_request& msg) override;

  // See interface for documentation.
  void send_stop_request(const fapi::stop_request& msg) override;

  /// Sets the P5 responses notifier of this gateway.
  void set_p5_responses_notifier(fapi::p5_responses_notifier& p5_resp_notifier) { p5_notifier = &p5_resp_notifier; }

  /// Sets the error indication notifier of this gateway.
  void set_error_indication_notifier(fapi::error_indication_notifier& err_notifier) { error_notifier = &err_notifier; }

private:
  /// Applies the contents of the given configuration request. Returns the response to send back.
  fapi::config_response apply_config_request(const fapi::config_request& msg);

  /// Notifies an error indication for the given message.
  void notify_error(fapi::message_type_id msg_id, fapi::error_code_id error_code);

  const unsigned                                 sector;
  ocudulog::basic_logger&                        logger;
  task_executor&                                 executor;
  upper_phy_operation_controller&                upper_phy_controller;
  const fapi::phy_capabilities                   caps;
  std::shared_ptr<precoding_codebook_repository> pm_repo;
  p5_cell_state_machine                          state_machine;
  fapi::p5_responses_notifier*                   p5_notifier    = nullptr;
  fapi::error_indication_notifier*               error_notifier = nullptr;
  stop_event_source                              stop_manager;
};

} // namespace fapi_adaptor
} // namespace ocudu
