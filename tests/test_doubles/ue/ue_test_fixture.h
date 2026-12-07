// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/timers.h"
#include <algorithm>
#include <chrono>
#include <gtest/gtest.h>
#include <vector>

namespace ocudu::oue {

/// \brief Test fixture with virtual time and manually scheduled workers.
///
/// Register additional workers in SetUp(). Call stop_workers() in the derived destructor before destroying any
/// registered worker or derived state that queued tasks depend on. The base destructor stops remaining workers
/// before destroying the timer manager.
class ue_deterministic_test : public ::testing::Test
{
  static constexpr unsigned worker_queue_size = 1024;
  static constexpr unsigned max_drain_rounds  = 100'000;

protected:
  ue_deterministic_test()
  {
    add_worker(rt_worker);
    add_worker(ctrl_worker);
    // Use the process-wide sink so fixture order cannot affect logger bindings.
    ocudulog::init();
    (void)get_default_byte_buffer_segment_pool();
  }

  ~ue_deterministic_test() override { stop_workers(); }

  void TearDown() override
  {
    if (HasFailure()) {
      ocudulog::flush();
    }
  }

  /// Advances virtual time one millisecond at a time, draining workers after each tick and after on_tick().
  /// Leaves time and pending tasks untouched for nonpositive durations.
  void advance_ms(std::chrono::milliseconds duration)
  {
    for (; duration > std::chrono::milliseconds::zero(); --duration) {
      timers.tick();
      run_pending();
      on_tick();
      run_pending();
    }
  }

  void advance_ms(unsigned ms) { advance_ms(std::chrono::milliseconds{ms}); }

  /// Runs one task per worker per round until all workers are idle or the round limit is reached.
  void run_pending()
  {
    for (unsigned round = 0; round != max_drain_rounds; ++round) {
      bool ran_task = false;
      for (manual_task_worker* worker : workers) {
        if (worker->try_run_next()) {
          ran_task = true;
        }
      }
      if (not ran_task) {
        return;
      }
    }
    if (std::any_of(workers.begin(), workers.end(), [](const auto* worker) { return worker->has_pending_tasks(); })) {
      ADD_FAILURE() << "Worker queues did not drain after " << max_drain_rounds << " rounds";
    }
  }

  /// Registers a worker once during fixture setup.
  void add_worker(manual_task_worker& worker) { workers.push_back(&worker); }

  /// Stops all registered workers, discards their queued tasks and clears the registrations.
  void stop_workers()
  {
    for (manual_task_worker* worker : workers) {
      worker->stop();
    }
    workers.clear();
  }

  /// Runs after the timer tick and initial worker drain on each simulated millisecond.
  virtual void on_tick() {}

  // The workers outlive the timer manager, which holds references to them.
  manual_task_worker rt_worker{worker_queue_size, false, true};
  manual_task_worker ctrl_worker{worker_queue_size, false, true};
  timer_manager      timers;
  timer_factory      rt_timer_factory{timers, rt_worker};
  timer_factory      ctrl_timer_factory{timers, ctrl_worker};

private:
  /// Non-owning worker pointers in drain order.
  std::vector<manual_task_worker*> workers;
};

} // namespace ocudu::oue
