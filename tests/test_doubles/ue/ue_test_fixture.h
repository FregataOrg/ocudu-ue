// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "tests/test_doubles/utils/test_rng.h"
#include "ocudu/adt/byte_buffer.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/timers.h"
#include "fmt/format.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <gtest/gtest.h>

namespace ocudu::oue {

/// Test fixture with virtual time and manually scheduled workers.
class ue_deterministic_test : public ::testing::Test
{
  static constexpr size_t worker_queue_size = 1024;

protected:
  ue_deterministic_test() : previous_log_sink(ocudulog::get_default_sink())
  {
    ocudulog::set_default_sink(ocudulog::fetch_stderr_sink("ue_test"));
    ocudulog::init();
    (void)get_default_byte_buffer_segment_pool();
  }

  ~ue_deterministic_test() override
  {
    // Discard queued tasks while the timer manager is alive, since tasks can own timer handles.
    rt_worker.stop();
    ctrl_worker.stop();
    ocudulog::set_default_sink(previous_log_sink);
  }

  void TearDown() override
  {
    if (HasFailure()) {
      ocudulog::flush();
      fmt::print(stderr, "[   TEST   ] UE fixture iteration seed: {}\n", static_cast<int32_t>(test_rng::seed()));
    }
  }

  /// Advances virtual time and drains both workers after each millisecond.
  void advance_ms(std::chrono::milliseconds duration)
  {
    for (auto elapsed = std::chrono::milliseconds::zero(); elapsed < duration; ++elapsed) {
      timers.tick();
      run_pending();
    }
  }

  void advance_ms(unsigned ms) { advance_ms(std::chrono::milliseconds{ms}); }

  /// Runs deferred tasks until both workers are idle.
  void run_pending()
  {
    do {
      rt_worker.run_pending_tasks();
      ctrl_worker.run_pending_tasks();
    } while (rt_worker.has_pending_tasks() or ctrl_worker.has_pending_tasks());
  }

  // The workers outlive the timer manager, which holds references to them.
  manual_task_worker rt_worker{worker_queue_size, false, true};
  manual_task_worker ctrl_worker{worker_queue_size, false, true};
  timer_manager      timers;
  timer_factory      rt_timer_factory{timers, rt_worker};
  timer_factory      ctrl_timer_factory{timers, ctrl_worker};

private:
  ocudulog::sink& previous_log_sink;
};

} // namespace ocudu::oue
