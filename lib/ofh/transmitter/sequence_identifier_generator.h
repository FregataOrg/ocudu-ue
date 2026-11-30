// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/support/ocudu_assert.h"
#include <array>
#include <atomic>

namespace ocudu {
namespace ofh {

/// \brief Sequence identifier generator.
///
/// The generator tracks one sequence identifier counter per eAxC stream. Calls with the same eAxC index draw from
/// the same counter, and eAxCs of different lists or directions use separate generators.
class sequence_identifier_generator
{
  /// Number of counters, sized for the worst case of a combined uplink/PRACH eAxC list.
  static constexpr unsigned NOF_COUNTERS = MAX_NOF_SUPPORTED_EAXC * 2U;

  std::array<std::atomic<uint8_t>, NOF_COUNTERS> counters;

public:
  /// Constructs a generator with one sequence identifier counter per eAxC stream, initialized to the given value.
  explicit sequence_identifier_generator(unsigned init_value = 0)
  {
    for (unsigned i = 0; i != NOF_COUNTERS; ++i) {
      counters[i] = init_value;
    }
  }

  /// Generates and returns a new sequence identifier for the eCPRI message stream of the given eAxC index.
  uint8_t generate(eaxc_index_t eaxc_index)
  {
    ocudu_assert(eaxc_index.value() < NOF_COUNTERS,
                 "Invalid eAxC index '{}'. Maximum eAxC index is '{}'",
                 eaxc_index.value(),
                 NOF_COUNTERS - 1U);

    return counters[eaxc_index.value()].fetch_add(1, std::memory_order_relaxed);
  }
};

} // namespace ofh
} // namespace ocudu
