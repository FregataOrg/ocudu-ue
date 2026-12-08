// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/slot_point.h"
#include "ocudu/support/executors/task_executor.h"
#include "ocudu/support/timers.h"

namespace ocudu::oue {

/// \brief Slot-driven source of millisecond timer ticks.
///
/// Only forward indications advance the clock. Indications and epoch changes run on the slot executor. Between epoch
/// changes, indications have the same numerology and a gap of less than half an SFN cycle. The timer manager outlives
/// all deferred ticks on the control executor.
class ue_slot_timer
{
public:
  ue_slot_timer(slot_point initial_slot, timer_manager& timers_, task_executor& tick_executor_) :
    last_slot(initial_slot), timers(timers_), tick_executor(tick_executor_)
  {
    ocudu_assert(initial_slot.valid(), "The timer epoch requires a valid slot");
  }

  ue_slot_timer(const ue_slot_timer&)            = delete;
  ue_slot_timer& operator=(const ue_slot_timer&) = delete;

  /// Sets a new epoch at any numerology and keeps counted ticks. Drops the old sub-millisecond remainder.
  /// With the slot preceding the first indication of the new epoch, the error is less than one millisecond.
  void reset_epoch(slot_point slot)
  {
    ocudu_assert(slot.valid(), "The timer epoch requires a valid slot");
    last_slot = slot;
  }

  /// Defers ticks for crossed subframe boundaries and retries any pending ticks.
  void on_slot_indication(slot_point slot)
  {
    ocudu_assert(slot.numerology() == last_slot.numerology(), "The slot timer requires a fixed numerology");
    const slot_difference elapsed_slots = slot - last_slot;
    if (elapsed_slots > 0) {
      // Include the previous slot's offset to count a boundary even when its first slot is skipped.
      const unsigned slots = last_slot.subframe_slot_index() + static_cast<unsigned>(elapsed_slots);
      pending_ticks += timer_duration{slots / slot.nof_slots_per_subframe()};
      last_slot = slot;
    }

    if (pending_ticks == timer_duration::zero()) {
      return;
    }
    if (tick_executor.defer([manager = &timers, remaining = pending_ticks]() mutable {
          for (; remaining > timer_duration::zero(); --remaining) {
            manager->tick();
          }
        })) {
      pending_ticks = timer_duration::zero();
    }
  }

private:
  slot_point     last_slot;
  timer_manager& timers;
  task_executor& tick_executor;
  timer_duration pending_ticks{0};
};

} // namespace ocudu::oue
