// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include <cstdint>

namespace ocudu {
namespace ofh {

/// \brief Open Fronthaul sequence identifier checker.
///
/// The checker tracks the expected sequence identifier of every eAxC of the reception eAxC list given at
/// construction. The list is the one of a single reception direction (uplink data or PRACH) of one sector; checkers
/// of different directions are independent.
class sequence_id_checker
{
public:
  /// Default destructor.
  virtual ~sequence_id_checker() = default;

  /// \brief Updates the expected sequence identifier value for the given eAxC and compares it with the given
  /// sequence identifier, returning the difference between them.
  ///
  /// A negative difference means that the sequence identifier is from the past.
  /// A difference of 0 means that the current sequence identifier matches the expected.
  /// A positive difference means that the sequence identifier belongs to the future. In this case, the expected
  /// sequence identifier is updated with the given sequence identifier.
  virtual int update_and_compare_seq_id(eaxc_index_t eaxc_index, uint8_t seq_id) = 0;
};

} // namespace ofh
} // namespace ocudu
