// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/fapi/p7/p7_slot_indication_notifier.h"
#include "ocudu/ran/slot_point_extended.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstdint>

namespace ocudu {

/// \brief Derives the HyperSFN of the radio frame that the lower layers report as \c sfn.
///
/// FAPI SLOT.indication messages only carry an SFN (0..1023), so the O-DU high must reconstruct the HyperSFN on its
/// own. \c clock_frame_count gives the number of radio frames elapsed since the Unix epoch, as measured by the host
/// clock, and \c sfn selects which of the nearby radio frames the lower layers are actually reporting.
///
/// The returned HyperSFN always satisfies <tt>(hyper_sfn * NOF_SFNS + sfn) == clock_frame_count</tt> modulo the
/// HyperSFN range. That keeps the composed slot point monotonic across SFN wrap-arounds, and identical for all the
/// time-aligned cells of the DU even when they sample the host clock on opposite sides of a radio frame boundary.
///
/// \remark The correction is bounded to half the SFN range: the host clock may lag the lower layers by up to 512 radio
/// frames and lead them by up to 511, i.e. slightly over 5 seconds either way.
inline unsigned compute_hyper_sfn(uint64_t clock_frame_count, uint32_t sfn)
{
  ocudu_assert(sfn < NOF_SFNS, "Invalid SFN={} reported by the lower layers", sfn);
  ocudu_assert(clock_frame_count >= NOF_SFNS, "Invalid clock frame count={}", clock_frame_count);

  // Number of radio frames to add to the clock-derived count for its SFN to match the reported one.
  const uint64_t offset = (NOF_SFNS + sfn - clock_frame_count % NOF_SFNS) % NOF_SFNS;

  // Both "clock_frame_count + offset" and "clock_frame_count + offset - NOF_SFNS" carry the reported SFN. Take the one
  // closest to the clock-derived count.
  const uint64_t frame_count =
      (offset <= NOF_SFNS / 2) ? clock_frame_count + offset : clock_frame_count + offset - NOF_SFNS;

  return (frame_count / NOF_SFNS) % NOF_HYPER_SFNS;
}

/// Slot point extender adaptor. This object listens to FAPI SLOT.indication messages from the Split 6 O-DU high and
/// generates an extended slot point by pairing the slot in the indication with the HyperSFN that the host time places
/// it in.
class slot_point_extender_adaptor : public fapi::p7_slot_indication_notifier
{
  fapi::p7_slot_indication_notifier& notifier;

public:
  explicit slot_point_extender_adaptor(fapi::p7_slot_indication_notifier& notifier_) : notifier(notifier_) {}

  void on_slot_indication(const fapi::slot_indication& msg) override;
};

} // namespace ocudu
