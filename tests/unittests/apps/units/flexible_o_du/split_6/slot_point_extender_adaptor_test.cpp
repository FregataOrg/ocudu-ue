// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/units/flexible_o_du/split_6/o_du_high/slot_point_extender_adaptor.h"
#include "ocudu/ran/slot_point_extended.h"
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

/// Number of radio frames per HyperSFN cycle.
constexpr uint64_t frames_per_hyper_sfn_cycle = NOF_SFNS * NOF_HYPER_SFNS;

/// Plausible clock-derived radio frame count, i.e. a bit over 55 years worth of 10ms radio frames. It starts a
/// HyperSFN cycle, so that a correction of either sign crosses the boundary at which the HyperSFN steps.
constexpr uint64_t base_frame_count = 175'000'000'000ULL - (175'000'000'000ULL % (NOF_SFNS * NOF_HYPER_SFNS));

/// \brief Offset, in radio frames, between the frame the host clock counts and the frame the lower layers report.
///
/// The lower layers number their frames from their own epoch, so their SFN does not agree with a frame count taken
/// from the Unix epoch. The offset is fixed for a given deployment but is not zero, and it is the case in which a
/// HyperSFN taken from the clock alone disagrees with the reported SFN.
constexpr int64_t sfn_phase_offset = 377;

/// Returns the SFN that the lower layers report when the host clock is at the given radio frame.
uint32_t reported_sfn(uint64_t clock_frame_count, int64_t phase_offset)
{
  return static_cast<uint32_t>((static_cast<int64_t>(clock_frame_count) + phase_offset) % NOF_SFNS);
}

/// Returns the absolute radio frame that the given HyperSFN and SFN represent.
uint64_t reconstructed_frame(unsigned hyper_sfn, uint32_t sfn)
{
  return static_cast<uint64_t>(hyper_sfn) * NOF_SFNS + sfn;
}

} // namespace

TEST(slot_point_extender_adaptor_test, reconstructs_the_frame_that_the_lower_layers_report)
{
  // Sweep the whole range of phase offsets that the correction must resolve.
  for (int64_t phase = -511; phase != 512; ++phase) {
    const uint32_t sfn       = reported_sfn(base_frame_count, phase);
    const unsigned hyper_sfn = compute_hyper_sfn(base_frame_count, sfn);

    const uint64_t expected = (base_frame_count + phase) % frames_per_hyper_sfn_cycle;
    ASSERT_EQ(reconstructed_frame(hyper_sfn, sfn), expected) << "Wrong frame for phase offset=" << phase;
  }
}

TEST(slot_point_extender_adaptor_test, resolves_a_phase_offset_of_exactly_half_the_sfn_range)
{
  // At half the SFN range both candidate frames are equally close. The tie must resolve forwards, and must resolve
  // the same way every time, otherwise the HyperSFN would flap between two values.
  const uint64_t clock_frame_count = base_frame_count - NOF_SFNS / 2;
  const uint32_t sfn               = reported_sfn(clock_frame_count, static_cast<int64_t>(NOF_SFNS / 2));

  const unsigned hyper_sfn = compute_hyper_sfn(clock_frame_count, sfn);
  for (unsigned i = 0; i != 4; ++i) {
    ASSERT_EQ(compute_hyper_sfn(clock_frame_count, sfn), hyper_sfn);
  }
  ASSERT_EQ(reconstructed_frame(hyper_sfn, sfn), (clock_frame_count + NOF_SFNS / 2) % frames_per_hyper_sfn_cycle);
}

TEST(slot_point_extender_adaptor_test, cells_sampling_the_clock_across_a_frame_boundary_agree_on_the_hyper_sfn)
{
  // The base frame starts a HyperSFN cycle, i.e. the boundary where a clock-only HyperSFN steps.
  const uint64_t frame_count = base_frame_count;
  const uint32_t sfn         = static_cast<uint32_t>(frame_count % NOF_SFNS);
  ASSERT_EQ(sfn, 0U) << "Test expects a HyperSFN cycle to start at SFN=0";

  // One cell samples the clock after the boundary, the other one just before it. Both report the same radio frame, so
  // they must end up in the same HyperSFN.
  ASSERT_EQ(compute_hyper_sfn(frame_count, sfn), compute_hyper_sfn(frame_count - 1, sfn));
}

TEST(slot_point_extender_adaptor_test, slot_point_advances_by_one_frame_across_an_sfn_wrap_around)
{
  // The HyperSFN counts radio frames, whose duration does not depend on the numerology. Check every SCS.
  for (subcarrier_spacing scs : {subcarrier_spacing::kHz15,
                                 subcarrier_spacing::kHz30,
                                 subcarrier_spacing::kHz60,
                                 subcarrier_spacing::kHz120,
                                 subcarrier_spacing::kHz240}) {
    // Walk over two SFN wrap-arounds, with the clock and the reported SFN out of phase.
    const uint64_t first_frame_count = base_frame_count - 4;

    slot_point_extended prev;
    for (uint64_t i = 0; i != 2 * NOF_SFNS + 8; ++i) {
      const uint64_t frame_count = first_frame_count + i;
      const uint32_t sfn         = reported_sfn(frame_count, sfn_phase_offset);
      const auto     slot        = slot_point_extended(slot_point(scs, sfn, 0), compute_hyper_sfn(frame_count, sfn));

      ASSERT_EQ(slot.sfn(), sfn);
      if (prev.valid()) {
        ASSERT_EQ(slot - prev, static_cast<int>(slot.nof_slots_per_frame()))
            << "Slot point jumped at scs=" << to_string(scs) << ", clock frame=" << frame_count;
      }
      prev = slot;
    }
  }
}

TEST(slot_point_extender_adaptor_test, cells_of_different_scs_reporting_the_same_frame_agree_on_the_hyper_sfn)
{
  // The HyperSFN depends only on the radio frame, so cells that report the same frame must agree on it whatever
  // their numerology. The composed slot points then represent the same instant in each cell's own numerology.
  const uint64_t frame_count = base_frame_count + 7;
  const uint32_t sfn         = reported_sfn(frame_count, sfn_phase_offset);
  const unsigned hyper_sfn   = compute_hyper_sfn(frame_count, sfn);

  for (subcarrier_spacing scs : {subcarrier_spacing::kHz15,
                                 subcarrier_spacing::kHz30,
                                 subcarrier_spacing::kHz60,
                                 subcarrier_spacing::kHz120,
                                 subcarrier_spacing::kHz240}) {
    const auto slot = slot_point_extended(slot_point(scs, sfn, 0), hyper_sfn);

    ASSERT_EQ(slot.hyper_sfn(), hyper_sfn) << "Unexpected HyperSFN for scs=" << to_string(scs);
    ASSERT_EQ(slot.sfn(), sfn) << "Unexpected SFN for scs=" << to_string(scs);
    // The slot count is the same instant expressed in this cell's numerology.
    ASSERT_EQ(slot.count(), reconstructed_frame(hyper_sfn, sfn) * slot.nof_slots_per_frame());
  }
}

TEST(slot_point_extender_adaptor_test, clock_drift_does_not_change_the_reconstructed_frame)
{
  // Radio frame the lower layers report. It starts a HyperSFN cycle, so a drifting clock crosses the boundary at
  // which a clock-only HyperSFN would step.
  const uint64_t frame_count = base_frame_count;
  const uint32_t sfn         = static_cast<uint32_t>(frame_count % NOF_SFNS);
  const uint64_t expected    = frame_count % frames_per_hyper_sfn_cycle;

  for (int64_t drift = -511; drift != 512; ++drift) {
    const uint64_t drifted_clock = static_cast<uint64_t>(static_cast<int64_t>(frame_count) + drift);
    const unsigned hyper_sfn     = compute_hyper_sfn(drifted_clock, sfn);

    ASSERT_EQ(reconstructed_frame(hyper_sfn, sfn), expected) << "Wrong frame for clock drift=" << drift;
  }
}
