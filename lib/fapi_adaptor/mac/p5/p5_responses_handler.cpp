// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "p5_responses_handler.h"
#include "p5_transaction_outcome_manager.h"
#include "ocudu/fapi/common/error_indication.h"
#include "ocudu/fapi/p5/p5_messages.h"
#include "ocudu/fapi_adaptor/p5_compat/phy_capability_translator.h"

using namespace ocudu;
using namespace fapi_adaptor;

void p5_responses_handler::on_param_response(const fapi::param_response& msg)
{
  auto token = stop_manager.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!fapi_ctrl_executor.defer([this, error_code = msg.error_code, caps = msg.caps, tk = std::move(token)]() {
        bool success = error_code == fapi::error_code_id::msg_ok;

        // Publish the capabilities before the transaction completes, so that the procedure that awaits it observes
        // them.
        if (success && caps.has_value()) {
          caps_store.store(to_phy_cell_capabilities(*caps));
        } else if (success) {
          logger.warning("PARAM.response carries no capabilities");
        }

        // Set the transaction result.
        transaction_manager.param_response_outcome.set(success);
      })) {
    logger.warning("FAPI control executor: failed to enqueue task to set the PARAM.response awaitable");
  }
}

void p5_responses_handler::on_config_response(const fapi::config_response& msg)
{
  // Reset the SLOT.indication processed flag.
  slot_indication_processed.store(false, std::memory_order_relaxed);

  auto token = stop_manager.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!fapi_ctrl_executor.defer([this,
                                 error_code   = msg.error_code,
                                 invalid      = msg.invalid_or_unsupported_tlvs,
                                 idle_only    = msg.idle_only_tlvs,
                                 running_only = msg.running_only_tlvs,
                                 missing      = msg.missing_tlvs,
                                 tk           = std::move(token)]() {
        for (uint16_t tag : invalid) {
          logger.warning("CONFIG.response reports TLV 0x{:04x} as invalid or unsupported", tag);
        }
        for (uint16_t tag : idle_only) {
          logger.warning("CONFIG.response reports TLV 0x{:04x} as configurable only while the PHY is idle", tag);
        }
        for (uint16_t tag : running_only) {
          logger.warning("CONFIG.response reports TLV 0x{:04x} as configurable only while the PHY is running", tag);
        }
        for (uint16_t tag : missing) {
          logger.warning("CONFIG.response reports TLV 0x{:04x} as missing", tag);
        }

        // Set the transaction result.
        transaction_manager.config_response_outcome.set(error_code == fapi::error_code_id::msg_ok);
      })) {
    logger.warning("FAPI control executor: failed to enqueue task to set the CONFIG.response awaitable");
  }
}

void p5_responses_handler::on_stop_indication(const fapi::stop_indication& msg)
{
  auto token = stop_manager.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!fapi_ctrl_executor.defer([this, tk = std::move(token)]() {
        // Receiving the STOP.indication message means the stop procedure finished successfully. In case of error, it
        // gets reported by an ERROR.indication.
        transaction_manager.stop_response_outcome.set(true);
      })) {
    logger.warning("FAPI control executor: failed to enqueue task to set the STOP.indication awaitable");
  }
}

void p5_responses_handler::handle_slot_indication(const mac_cell_timing_context& context)
{
  // Set the outcome of the transaction using the first SLOT.indication. Ignore after that first SLOT.indication. This
  // avoids to set the outcome of the transaction for every SLOT.indication.
  if (OCUDU_LIKELY(slot_indication_processed.load(std::memory_order_relaxed))) {
    return;
  }

  auto token = stop_manager.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!fapi_ctrl_executor.defer([this, tk = std::move(token)]() {
        transaction_manager.start_outcome.set(true);
        // Mark the SLOT.indication processed flag.
        slot_indication_processed.store(true, std::memory_order_relaxed);
      })) {
    logger.warning("FAPI control executor: failed to enqueue task to set the START.request awaitable");
  }
}

void p5_responses_handler::on_error_indication(const fapi::error_indication& msg)
{
  auto token = stop_manager.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  if (!fapi_ctrl_executor.defer([this, msg_id = msg.message_id, tk = std::move(token)]() {
        switch (msg_id) {
          case fapi::message_type_id::param_request:
            logger.warning("Dropped ERROR.indication message as PARAM.request does not trigger an ERROR.indication");
            return;
          case fapi::message_type_id::config_request:
            logger.warning("Dropped ERROR.indication message as CONFIG.request does not trigger an ERROR.indication");
            return;
          case fapi::message_type_id::start_request:
            transaction_manager.start_outcome.set(false);
            return;
          case fapi::message_type_id::stop_request:
            transaction_manager.stop_response_outcome.set(false);
            return;
          default:
            break;
        }
      })) {
    logger.warning("FAPI control executor: failed to enqueue task to set the start/stop coroutines awaitable");
  }
}
