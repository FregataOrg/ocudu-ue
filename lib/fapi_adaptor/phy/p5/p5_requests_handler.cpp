// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "p5_requests_handler.h"
#include "ocudu/fapi/common/error_indication.h"
#include "ocudu/fapi/common/error_indication_notifier.h"
#include "ocudu/fapi/p5/p5_responses_notifier.h"
#include "ocudu/fapi/p5/p5_tlv_tags.h"
#include "ocudu/fapi_adaptor/phy/p5/phy_fapi_p5_sector_fastpath_adaptor_config.h"
#include "ocudu/phy/upper/upper_phy_operation_controller.h"
#include "ocudu/support/executors/task_executor.h"

using namespace ocudu;
using namespace fapi_adaptor;

namespace {

class p5_notifier_dummy : public fapi::p5_responses_notifier
{
public:
  void on_config_response(const fapi::config_response& msg) override {}
  void on_param_response(const fapi::param_response& msg) override {}
  void on_stop_indication(const fapi::stop_indication& msg) override {}
};

class error_indication_notifier_dummy : public fapi::error_indication_notifier
{
public:
  void on_error_indication(const fapi::error_indication& msg) override {}
};

} // namespace

static p5_notifier_dummy               p5_dummy_notifier;
static error_indication_notifier_dummy dummy_error_notifier;

p5_requests_handler::p5_requests_handler(const phy_fapi_p5_sector_fastpath_adaptor_config&       config,
                                         const phy_fapi_p5_sector_fastpath_adaptor_dependencies& dependencies) :
  sector(config.sector_id),
  logger(dependencies.logger),
  executor(dependencies.executor),
  upper_phy_controller(dependencies.upper_phy_controller),
  caps(config.caps),
  pm_repo(dependencies.pm_repo),
  p5_notifier(&p5_dummy_notifier),
  error_notifier(&dummy_error_notifier)
{
  ocudu_assert(pm_repo, "Invalid precoding codebook repository");
}

p5_requests_handler::~p5_requests_handler()
{
  stop_manager.stop();
}

void p5_requests_handler::notify_error(fapi::message_type_id msg_id, fapi::error_code_id error_code)
{
  fapi::error_indication indication;
  indication.message_id = msg_id;
  indication.error_code = error_code;

  error_notifier->on_error_indication(indication);
}

void p5_requests_handler::send_param_request(const fapi::param_request& msg)
{
  fapi::param_response response;
  response.error_code = state_machine.admit_param_request();

  // A running PHY reports no capabilities, as per SCF-222 Table 2.1.1.1-1.
  if (response.error_code == fapi::error_code_id::msg_ok) {
    response.caps = caps;
  } else {
    logger.warning(
        "Sector #{}: discarded PARAM.request received in the '{}' state", sector, to_string(state_machine.get_state()));
  }

  p5_notifier->on_param_response(response);
}

fapi::config_response p5_requests_handler::apply_config_request(const fapi::config_request& msg)
{
  fapi::config_response response;
  state_machine.admit_config_request(msg, response);

  if (response.error_code != fapi::error_code_id::msg_ok) {
    return response;
  }

  // The static entries establish the index space, so they are only set while the cell is not running. The state
  // machine has already rejected a table that arrives in the running state.
  if (msg.pm_table.has_value()) {
    pm_repo->reserve(caps.precoding_and_beamforming.num_precoding_matrices);
    pm_repo->configure(msg.pm_table->matrices);
    logger.info("Sector #{}: configured {} static precoding matrices out of a capacity of {}",
                sector,
                msg.pm_table->matrices.size(),
                pm_repo->capacity());
  }

  // A dynamic entry is written in place, which the slot path tolerates because the table never moves. An index that
  // the static codebook owns would race with a transmission in flight, so it is rejected instead.
  for (const fapi::precoding_matrix_entry& entry : msg.pm_entries) {
    if (!pm_repo->is_dynamic_entry(entry.pm_idx)) {
      response.invalid_or_unsupported_tlvs.push_back(to_value(fapi::config_tlv_tag::precoding_matrix));
      response.error_code = fapi::error_code_id::msg_invalid_config;
      logger.warning("Sector #{}: rejected precoding matrix index={}, it is not a dynamic entry", sector, entry.pm_idx);

      return response;
    }
  }
  for (const fapi::precoding_matrix_entry& entry : msg.pm_entries) {
    pm_repo->configure_entry(entry.pm_idx, entry.matrix);
  }

  return response;
}

void p5_requests_handler::send_config_request(const fapi::config_request& msg)
{
  fapi::config_response response = apply_config_request(msg);

  if (response.error_code == fapi::error_code_id::msg_ok) {
    state_machine.on_config_applied();
  } else {
    logger.warning(
        "Sector #{}: rejected CONFIG.request received in the '{}' state", sector, to_string(state_machine.get_state()));
  }

  p5_notifier->on_config_response(response);
}

void p5_requests_handler::send_start_request(const fapi::start_request& msg)
{
  if (!state_machine.admit_start_request()) {
    logger.warning(
        "Sector #{}: discarded START.request received in the '{}' state", sector, to_string(state_machine.get_state()));
    notify_error(fapi::message_type_id::start_request, fapi::error_code_id::msg_invalid_state);

    return;
  }

  if (pm_repo->empty()) {
    logger.warning("Sector #{}: starting with an empty precoding table", sector);
  }

  if (!executor.defer([this, token = stop_manager.get_token()]() { upper_phy_controller.start(); })) {
    logger.warning("Sector #{}: PHY-FAPI P5 sector adaptor failed to enqueue start task ", sector);
  }
}

void p5_requests_handler::send_stop_request(const fapi::stop_request& msg)
{
  if (!state_machine.admit_stop_request()) {
    logger.warning(
        "Sector #{}: discarded STOP.request received in the '{}' state", sector, to_string(state_machine.get_state()));
    notify_error(fapi::message_type_id::stop_request, fapi::error_code_id::msg_invalid_state);

    return;
  }

  if (!executor.defer([this, token = stop_manager.get_token()]() {
        upper_phy_controller.stop();

        fapi::stop_indication indication;
        p5_notifier->on_stop_indication(indication);
      })) {
    logger.warning("Sector #{}: PHY-FAPI P5 sector adaptor failed to enqueue stop task ", sector);
  }
}
