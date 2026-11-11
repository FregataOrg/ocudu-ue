// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "helpers.h"
#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ofh/receiver/ofh_sequence_id_checker.h"

namespace ocudu {

/// [Implementation defined] Maximum eAxC identifier value tracked by the RU emulator.
constexpr unsigned EMULATOR_MAX_SUPPORTED_EAXC_ID = 64;

/// RU emulator sequence identifier checker.
class ru_emulator_seq_id_checker
{
  using kpi_counter = ru_emu_stats::kpi_counter;

  std::string                                             port_type;
  ocudulog::basic_logger&                                 logger;
  std::unique_ptr<ofh::sequence_id_checker>               seq_id_checker;
  std::vector<ofh::eaxc_id_t>                             eaxc_list;
  std::array<kpi_counter, EMULATOR_MAX_SUPPORTED_EAXC_ID> counters;
  ofh::slot_symbol_point                                  last_valid_symbol_point;

public:
  /// Constructor.
  ru_emulator_seq_id_checker(const std::string&                        port_type_,
                             ocudulog::basic_logger&                   logger_,
                             std::unique_ptr<ofh::sequence_id_checker> seq_id_checker_,
                             std::vector<ofh::eaxc_id_t>               eaxc_list_) :
    port_type(port_type_),
    logger(logger_),
    seq_id_checker(std::move(seq_id_checker_)),
    eaxc_list(std::move(eaxc_list_)),
    last_valid_symbol_point({}, 0, get_nsymb_per_slot(cyclic_prefix::NORMAL))
  {
  }

  void update_statistics(ofh::eaxc_id_t eaxc, uint8_t seq_id, ofh::slot_symbol_point symbol_point)
  {
    // Map the received eAxC identifier to its position in the configured direction list: the checker tracks one
    // sequence identifier stream per configured eAxC, not per identifier value.
    auto eaxc_index = ofh::position_of_eaxc_in_list(eaxc_list, eaxc);
    if (!eaxc_index.has_value()) {
      logger.warning("Dropped received Open Fronthaul User-Plane packet for {} eAxC value '{}' in slot '{}' symbol "
                     "'{}' as it is not configured",
                     port_type,
                     eaxc,
                     symbol_point.get_slot(),
                     symbol_point.get_symbol_index());
      return;
    }

    int nof_skipped_seq_id = seq_id_checker->update_and_compare_seq_id(*eaxc_index, seq_id);

    ocudu_assert(eaxc.value() < EMULATOR_MAX_SUPPORTED_EAXC_ID,
                 "Invalid eAxC value '{}'. Maximum eAxC value is '{}'",
                 eaxc,
                 EMULATOR_MAX_SUPPORTED_EAXC_ID);
    auto& counter = counters[eaxc.value()];

    // The message is from the past.
    if (nof_skipped_seq_id < 0) {
      logger.warning("Dropped received Open Fronthaul User-Plane packet for {} eAxC value '{}' in slot '{}' symbol "
                     "'{}' as sequence identifier field is from the past. Last valid slot was '{}', symbol '{}'",
                     port_type,
                     eaxc,
                     symbol_point.get_slot(),
                     symbol_point.get_symbol_index(),
                     last_valid_symbol_point.get_slot(),
                     last_valid_symbol_point.get_symbol_index());
      return counter.increment();
    }

    if (nof_skipped_seq_id > 0) {
      logger.warning("Slot '{}', symbol '{}': potentially lost '{}' messages sent by the DU on {} eAxC '{}'. Last "
                     "valid slot was '{}', symbol '{}'",
                     symbol_point.get_slot(),
                     symbol_point.get_symbol_index(),
                     nof_skipped_seq_id,
                     port_type,
                     eaxc,
                     last_valid_symbol_point.get_slot(),
                     last_valid_symbol_point.get_symbol_index());
      return counter.increment();
    }

    // The message sequence identifier matches the expected one.
    last_valid_symbol_point = symbol_point;
  }

  /// Calculates number of sequence identifier errors accumulated since last call to this function.
  uint64_t calculate_statistics(ofh::eaxc_id_t eaxc)
  {
    ocudu_assert(eaxc.value() < EMULATOR_MAX_SUPPORTED_EAXC_ID,
                 "Invalid eAxC value '{}'. Maximum eAxC value is '{}'",
                 eaxc,
                 EMULATOR_MAX_SUPPORTED_EAXC_ID);

    return counters[eaxc.value()].calculate_acc_value();
  }
};

} // namespace ocudu
