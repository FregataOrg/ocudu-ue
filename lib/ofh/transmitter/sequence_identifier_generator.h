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
  std::array<std::atomic<uint8_t>, MAX_NOF_SUPPORTED_EAXC> counters;

public:
  /// Constructs a generator with one sequence identifier counter per eAxC stream, initialized to the given value.
  explicit sequence_identifier_generator(unsigned init_value = 0)
  {
    for (unsigned i = 0; i != MAX_NOF_SUPPORTED_EAXC; ++i) {
      counters[i] = init_value;
    }
  }

  /// Generates and returns a new sequence identifier for the eCPRI message stream of the given eAxC index.
  uint8_t generate(eaxc_index_t eaxc_index)
  {
    ocudu_assert(eaxc_index.value() < MAX_NOF_SUPPORTED_EAXC,
                 "Invalid eAxC index '{}'. Maximum eAxC index is '{}'",
                 eaxc_index.value(),
                 MAX_NOF_SUPPORTED_EAXC - 1U);

    return counters[eaxc_index.value()].fetch_add(1, std::memory_order_relaxed);
  }
};

} // namespace ofh
} // namespace ocudu
