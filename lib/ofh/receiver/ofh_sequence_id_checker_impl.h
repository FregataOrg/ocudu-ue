// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/bounded_bitset.h"
#include "ocudu/adt/circular_map.h"
#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/ofh/receiver/ofh_sequence_id_checker.h"
#include "ocudu/support/math/bit_ops.h"

namespace ocudu {
namespace ofh {

/// \brief Open Fronthaul sequence identifier checker implementation.
///
/// Keeps a reordering window per eAxC that allows accepting messages that the transport network delivered out of
/// order. A sequence identifier is only reported as missing once it leaves the reordering window without having been
/// received.
///
/// \remark Only the sequence identifier is checked. Radio-transport level fragmentation, which requires checking the
/// subsequence identifier too, is not supported.
class sequence_id_checker_impl : public sequence_id_checker
{
  static constexpr int NOF_SEQUENCES_IDENTIFIERS      = 1u << 8;
  static constexpr int HALF_NOF_SEQUENCES_IDENTIFIERS = NOF_SEQUENCES_IDENTIFIERS / 2;
  /// Number of sequence identifiers that the reordering window spans.
  static constexpr unsigned WINDOW_SIZE = 16;
  /// Window positions that precede the first sequence identifier observed in an eAxC.
  static constexpr uint16_t PRECEDING_FIRST_SEQ_ID_MASK = 0xfffeU;

  /// Reordering window of an eAxC.
  struct window {
    /// Highest sequence identifier received so far.
    uint8_t highest_seq_id = 0;
    /// \brief Sequence identifiers received within the window.
    ///
    /// The bit in position \c i is set when the sequence identifier <tt>highest_seq_id - i</tt> was received.
    uint16_t received_mask = 0;
    /// \brief Sequence identifiers within the window that precede the first one observed in the eAxC.
    ///
    /// The bit in position \c i is set when the sequence identifier <tt>highest_seq_id - i</tt> was never observed
    /// because the receiver joined the stream in progress. These identifiers are accepted if they are delivered, and
    /// they are not reported as missing when they leave the window.
    uint16_t preceding_mask = 0;
  };

  bounded_bitset<MAX_SUPPORTED_EAXC_ID_VALUE>                       initialized;
  static_circular_map<uint8_t, window, MAX_SUPPORTED_EAXC_ID_VALUE> windows;

public:
  /// Default constructor.
  sequence_id_checker_impl() : initialized(MAX_SUPPORTED_EAXC_ID_VALUE)
  {
    for (unsigned K = 0; K != MAX_SUPPORTED_EAXC_ID_VALUE; ++K) {
      windows.emplace(K, window());
    }
  }

  // See interface for documentation.
  result update_and_compare_seq_id(unsigned eaxc, uint8_t seq_id) override
  {
    ocudu_assert(eaxc < MAX_SUPPORTED_EAXC_ID_VALUE,
                 "Invalid eAxC value '{}'. Maximum eAxC value is '{}'",
                 eaxc,
                 MAX_SUPPORTED_EAXC_ID_VALUE);

    auto& w = windows[eaxc];

    // First message is always valid and opens the window. The sequence identifiers preceding it are marked as such, so
    // that they are not reported as missing when they leave the window while they can still be delivered out of order.
    if (!initialized.test(eaxc)) {
      initialized.set(eaxc);
      w.highest_seq_id = seq_id;
      w.received_mask  = 1U;
      w.preceding_mask = PRECEDING_FIRST_SEQ_ID_MASK;

      return {};
    }

    int diff = get_seq_id_difference(seq_id, w.highest_seq_id);

    // Sequence identifier from the future: advance the window.
    if (diff > 0) {
      return advance_window(w, seq_id, diff);
    }

    unsigned position = -diff;

    // Sequence identifier older than the window.
    if (position >= WINDOW_SIZE) {
      return {message_status::too_old, 0};
    }

    // Sequence identifier already received.
    if ((w.received_mask >> position) & 1U) {
      return {message_status::duplicate, 0};
    }

    w.received_mask |= uint16_t(1U << position);
    w.preceding_mask &= uint16_t(~(1U << position));

    return {message_status::reordered, 0};
  }

private:
  /// \brief Advances the reordering window of the given eAxC up to the given sequence identifier.
  ///
  /// \return The status of the message and the number of sequence identifiers that left the window unreceived.
  static result advance_window(window& w, uint8_t seq_id, unsigned diff)
  {
    // Sequence identifiers that must not be reported as missing when they leave the window.
    uint16_t accounted_mask     = w.received_mask | w.preceding_mask;
    unsigned nof_missing_seq_id = 0;

    if (diff >= WINDOW_SIZE) {
      // The whole window is left behind, as well as the sequence identifiers that never got a place in it.
      nof_missing_seq_id = WINDOW_SIZE - count_ones(accounted_mask) + (diff - WINDOW_SIZE);
      w.received_mask    = 1U;
      w.preceding_mask   = 0;
    } else {
      // Count the sequence identifiers that are pushed out of the window without having been received.
      uint16_t pushed_out = accounted_mask >> (WINDOW_SIZE - diff);
      nof_missing_seq_id  = diff - count_ones(pushed_out);
      w.received_mask     = uint16_t(w.received_mask << diff) | 1U;
      w.preceding_mask    = uint16_t(w.preceding_mask << diff);
    }

    w.highest_seq_id = seq_id;

    return {message_status::advances_window, nof_missing_seq_id};
  }

  /// \brief Returns the difference between the given sequence identifier and the highest one received.
  ///
  /// A negative difference means that the sequence identifier is from the past, and a positive one that it is from the
  /// future.
  static int get_seq_id_difference(uint8_t seq_id, uint8_t highest_seq_id)
  {
    int a = static_cast<int>(seq_id) - static_cast<int>(highest_seq_id);
    if (a >= HALF_NOF_SEQUENCES_IDENTIFIERS) {
      return a - NOF_SEQUENCES_IDENTIFIERS;
    }
    if (a < -HALF_NOF_SEQUENCES_IDENTIFIERS) {
      return a + NOF_SEQUENCES_IDENTIFIERS;
    }
    return a;
  }
};

} // namespace ofh
} // namespace ocudu
