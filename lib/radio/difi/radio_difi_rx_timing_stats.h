// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

namespace ocudu {

/// \brief Distribution of how early received DIFI datagrams arrive, ahead of the time their samples are due.
///
/// A datagram's margin is the wall-clock time left, when it is read, before the last of its samples is due on the
/// anchored receive timeline. That timeline already trails the transmitter by the receive lag, so the margin shows how
/// much of the lag transport and peer jitter actually use: a margin that falls to zero means the lag only just
/// absorbed it. Recording never allocates, so it can sit on the receive path.
class radio_difi_rx_timing_stats
{
public:
  /// Width of one histogram bin.
  static constexpr std::chrono::microseconds BIN_WIDTH{25};
  /// Smallest margin the histogram resolves; anything below falls in the first bin.
  static constexpr std::chrono::microseconds MIN_MARGIN{-2000};
  /// Number of bins, covering [MIN_MARGIN, MIN_MARGIN + NOF_BINS * BIN_WIDTH); anything above falls in the last bin.
  static constexpr unsigned NOF_BINS = 480;

  /// Summary of the margins recorded since the last reset.
  struct summary {
    /// Data datagrams recorded.
    uint64_t nof_datagrams;
    /// Datagrams that arrived behind the samples already handed over, and were dropped.
    uint64_t nof_late;
    /// Smallest margin.
    std::chrono::microseconds min;
    /// Margins that 0.1%, 1% and 50% of the datagrams fall below, to the histogram resolution.
    std::chrono::microseconds p0_1;
    std::chrono::microseconds p1;
    std::chrono::microseconds p50;
  };

  /// Records the margin of one datagram.
  void record(std::chrono::nanoseconds margin);

  /// Records a datagram that arrived too late for any of its samples to be used.
  void record_late() { ++nof_late; }

  /// Returns the summary since the last reset, or nothing if no datagram was recorded.
  std::optional<summary> get_summary() const;

  /// Clears every count.
  void reset();

private:
  /// Returns the margin at the lower edge of the bin below which a fraction \p quantile of the datagrams fall.
  std::chrono::microseconds get_quantile(double quantile) const;

  std::array<uint32_t, NOF_BINS> bins          = {};
  uint64_t                       nof_datagrams = 0;
  uint64_t                       nof_late      = 0;
  std::chrono::nanoseconds       min_margin    = std::chrono::nanoseconds::max();
};

} // namespace ocudu
