// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_rx_timing_stats.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace std::chrono_literals;

TEST(RxTimingStats, NothingRecordedHasNoSummary)
{
  radio_difi_rx_timing_stats stats;
  EXPECT_FALSE(stats.get_summary().has_value());
}

TEST(RxTimingStats, QuantilesFollowTheLowTail)
{
  static constexpr unsigned NOF_DATAGRAMS = 1000;

  // 990 datagrams 1500 us early, 9 at 300 us, and one only 40 us early.
  radio_difi_rx_timing_stats stats;
  for (unsigned i = 0; i != NOF_DATAGRAMS - 10; ++i) {
    stats.record(1500us);
  }
  for (unsigned i = 0; i != 9; ++i) {
    stats.record(300us);
  }
  stats.record(40us);

  const auto summary = stats.get_summary();
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ(summary->nof_datagrams, NOF_DATAGRAMS);
  EXPECT_EQ(summary->nof_late, 0U);
  EXPECT_EQ(summary->min, 40us);
  // The quantiles are lower bin edges, at the bin width of 25 us.
  EXPECT_EQ(summary->p0_1, 25us);
  EXPECT_EQ(summary->p1, 300us);
  EXPECT_EQ(summary->p50, 1500us);
}

TEST(RxTimingStats, LateDatagramsAreCountedAndMarginsOutOfRangeClamp)
{
  radio_difi_rx_timing_stats stats;
  stats.record(-5ms);
  stats.record_late();
  stats.record(50ms);

  const auto summary = stats.get_summary();
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ(summary->nof_late, 1U);
  // The exact minimum is kept even below the histogram range, while the quantile stops at the first bin.
  EXPECT_EQ(summary->min, -5ms);
  EXPECT_EQ(summary->p0_1, radio_difi_rx_timing_stats::MIN_MARGIN);
  EXPECT_EQ(summary->p50, radio_difi_rx_timing_stats::MIN_MARGIN);
}

TEST(RxTimingStats, ResetClearsEverything)
{
  radio_difi_rx_timing_stats stats;
  stats.record(1ms);
  stats.record_late();
  stats.reset();
  EXPECT_FALSE(stats.get_summary().has_value());

  stats.record(2ms);
  const auto summary = stats.get_summary();
  ASSERT_TRUE(summary.has_value());
  EXPECT_EQ(summary->nof_datagrams, 1U);
  EXPECT_EQ(summary->nof_late, 0U);
  EXPECT_EQ(summary->min, 2ms);
}
