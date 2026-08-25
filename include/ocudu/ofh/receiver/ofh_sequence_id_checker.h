// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstdint>

namespace ocudu {
namespace ofh {

/// Open Fronthaul sequence identifier checker.
class sequence_id_checker
{
public:
  /// Status of a message with respect to the reordering window.
  enum class message_status {
    /// \brief The message carries a sequence identifier newer than any other received, and therefore it advances the
    /// reordering window.
    ///
    /// It is not necessarily the next expected sequence identifier, as the identifiers that it skips may still be
    /// delivered while they remain within the reordering window.
    advances_window,
    /// The message arrived out of order and is still within the reordering window.
    reordered,
    /// The sequence identifier was already received.
    duplicate,
    /// The sequence identifier is older than the reordering window.
    too_old
  };

  /// Result of checking the sequence identifier of a message.
  struct result {
    /// Status of the checked message.
    message_status status = message_status::advances_window;
    /// \brief Number of sequence identifiers that this message confirmed as missing.
    ///
    /// A sequence identifier is confirmed as missing when it leaves the reordering window without being received.
    unsigned nof_missing_seq_id = 0;
  };

  /// Default destructor.
  virtual ~sequence_id_checker() = default;

  /// \brief Checks the given sequence identifier for the given eAxC against the expected one.
  ///
  /// Messages whose status is \c advances_window or \c reordered shall be processed, while the rest shall be
  /// discarded.
  virtual result update_and_compare_seq_id(unsigned eaxc, uint8_t seq_id) = 0;
};

} // namespace ofh
} // namespace ocudu
