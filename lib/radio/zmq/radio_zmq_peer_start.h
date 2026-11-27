// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <atomic>
#include <cstdint>

namespace ocudu {

/// Tells where the current peer of a transmit channel starts in the stream of samples.
struct radio_zmq_peer_start {
  /// Number of times that a new peer started to request samples after the previous one disconnected.
  std::atomic<unsigned> count = {0};
  /// Index of the first sample that the latest of those peers receives.
  std::atomic<uint64_t> sample = {0};
};

} // namespace ocudu
