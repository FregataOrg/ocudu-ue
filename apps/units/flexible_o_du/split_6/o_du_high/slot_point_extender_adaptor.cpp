// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "slot_point_extender_adaptor.h"
#include "ocudu/fapi/p7/messages/slot_indication.h"
#include "ocudu/ran/slot_point_extended.h"
#include <chrono>

using namespace ocudu;

/// Duration of a radio frame.
static constexpr std::chrono::milliseconds frame_duration{NOF_SUBFRAMES_PER_FRAME * SUBFRAME_DURATION_MSEC};

/// Returns the number of radio frames elapsed since the Unix epoch, as measured by the host clock.
static uint64_t get_clock_frame_count()
{
  // Note: system_clock is used on purpose. The HyperSFN must be derived from a clock that shares its epoch with the
  // lower layers, which a monotonic clock does not.
  auto time_since_epoch =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch());

  return static_cast<uint64_t>(time_since_epoch / frame_duration);
}

void slot_point_extender_adaptor::on_slot_indication(const fapi::slot_indication& msg)
{
  const slot_point slot      = msg.slot.without_hyper_sfn();
  const unsigned   hyper_sfn = compute_hyper_sfn(get_clock_frame_count(), slot.sfn());

  // Generate and notify a new SLOT.indication with the hyper frame index.
  notifier.on_slot_indication(
      fapi::slot_indication{.slot = slot_point_extended(slot, hyper_sfn), .time_point = msg.time_point});
}
