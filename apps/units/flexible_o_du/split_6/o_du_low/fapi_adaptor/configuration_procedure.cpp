// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "configuration_procedure.h"
#include "ocudu/fapi/common/error_indication.h"
#include "ocudu/fapi/common/error_indication_notifier.h"
#include "ocudu/fapi/p5/p5_messages.h"
#include "ocudu/fapi/p5/p5_responses_notifier.h"

using namespace ocudu;
using namespace fapi;

namespace {

/// Dummy FAPI P5 responses notifier.
class p5_notifier_dummy : public p5_responses_notifier
{
public:
  void on_param_response(const param_response& msg) override
  {
    report_error("Dummy FAPI config message notifier cannot notify on PARAM.response");
  }

  void on_config_response(const config_response& msg) override
  {
    report_error("Dummy FAPI config message notifier cannot notify on CONFIG.response");
  }

  void on_stop_indication(const stop_indication& msg) override
  {
    report_error("Dummy FAPI config message notifier cannot notify on STOP.indication");
  }
};

class error_indication_notifier_dummy : public error_indication_notifier
{
public:
  void on_error_indication(const error_indication& msg) override
  {
    report_error("Dummy FAPI ERROR.indication notifier cannot notify errors");
  }
};

class p5_operational_change_request_notifier_dummy : public p5_operational_change_request_notifier
{
public:
  bool on_start_request(const cell_configuration& config) override { return false; }
  void on_stop_request() override {}
};

} // namespace

static p5_notifier_dummy                            p5_dummy_notifier;
static error_indication_notifier_dummy              p5_error_notifier;
static p5_operational_change_request_notifier_dummy p5_operational_change_notifier;

configuration_procedure::configuration_procedure(ocudulog::basic_logger& logger_, const phy_capabilities& caps_) :
  logger(logger_),
  caps(caps_),
  p5_notifier(&p5_dummy_notifier),
  error_notifier(&p5_error_notifier),
  cell_operation_notifier(&p5_operational_change_notifier)
{
}

void configuration_procedure::send_param_request(const fapi::param_request& msg)
{
  param_response response;
  response.error_code = state_machine.admit_param_request();

  // A running PHY reports no capabilities, as per SCF-222 Table 2.1.1.1-1.
  if (response.error_code == error_code_id::msg_ok) {
    response.caps = caps;
  }

  p5_notifier->on_param_response(response);
}

void configuration_procedure::send_config_request(const fapi::config_request& msg)
{
  config_response response;
  state_machine.admit_config_request(msg, response);

  if ((response.error_code == error_code_id::msg_ok) && !update_cell_config(msg)) {
    response.error_code = error_code_id::msg_invalid_config;
  }

  if (response.error_code == error_code_id::msg_ok) {
    state_machine.on_config_applied();
  }

  p5_notifier->on_config_response(response);
}

void configuration_procedure::send_start_request(const fapi::start_request& msg)
{
  // Unexpected status, notify error.
  if (!state_machine.admit_start_request()) {
    error_indication indication;
    indication.message_id = message_type_id::start_request;
    indication.error_code = error_code_id::msg_invalid_state;
    error_notifier->on_error_indication(indication);

    return;
  }

  // Status is configured. Create DU low and set the status to start.
  if (!cell_operation_notifier->on_start_request(cell_cfg)) {
    logger.error("Failed to start cell id '{}'", cell_cfg.pci);
    error_indication indication;
    indication.message_id = message_type_id::start_request;
    indication.error_code = error_code_id::msg_invalid_config;
    error_notifier->on_error_indication(indication);

    // The cell did not start, so return it to the configured state.
    state_machine.admit_stop_request();
  }
}

void configuration_procedure::send_stop_request(const fapi::stop_request& msg)
{
  // Unexpected status, notify error.
  if (!state_machine.admit_stop_request()) {
    error_indication indication;
    indication.message_id = message_type_id::stop_request;
    indication.error_code = error_code_id::msg_invalid_state;
    error_notifier->on_error_indication(indication);

    return;
  }

  cell_operation_notifier->on_stop_request();

  stop_indication indication;
  p5_notifier->on_stop_indication(indication);
}

bool configuration_procedure::update_cell_config(const fapi::config_request& msg)
{
  // A reconfiguration that carries no cell configuration leaves the current one in place.
  if (msg.cell_cfg.has_value()) {
    cell_cfg = *msg.cell_cfg;
  }

  return true;
}
