// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include <functional>
#include <gtest/gtest-spi.h>
#include <utility>
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;
using namespace std::chrono_literals;

TEST_F(ue_deterministic_test, timer_fires_at_fifty_milliseconds)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  std::vector<tick_point_t> expiry_ticks;
  auto                      timer = rt_timer_factory.create_timer();
  timer.set(50ms, [&]() { expiry_ticks.push_back(timers.now()); });
  timer.run();

  advance_ms(49);
  EXPECT_TRUE(expiry_ticks.empty());
  EXPECT_TRUE(timer.is_running());

  advance_ms(1ms);
  EXPECT_EQ(expiry_ticks, (std::vector<tick_point_t>{50}));
  EXPECT_TRUE(timer.has_expired());

  timer.run();
  advance_ms(51ms);
  EXPECT_EQ(expiry_ticks, (std::vector<tick_point_t>{50, 100}));
}

TEST_F(ue_deterministic_test, drains_tasks_deferred_between_workers)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  std::vector<unsigned> order;
  ASSERT_TRUE(ctrl_worker.defer([&]() {
    order.push_back(1);
    ASSERT_TRUE(rt_worker.defer([&]() {
      order.push_back(2);
      ASSERT_TRUE(ctrl_worker.defer([&]() { order.push_back(3); }));
    }));
  }));

  EXPECT_TRUE(order.empty());
  run_pending();
  EXPECT_EQ(order, (std::vector<unsigned>{1, 2, 3}));
  EXPECT_FALSE(rt_worker.has_pending_tasks());
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
  EXPECT_EQ(timers.now(), 0U);
}

TEST_F(ue_deterministic_test, teardown_discards_tasks_owning_timers)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  auto timer = ctrl_timer_factory.create_timer();
  timer.set(50ms);
  timer.run();
  // ASan detects a use-after-free if the queued handle releases its timer after the timer manager is destroyed.
  ASSERT_TRUE(ctrl_worker.defer([timer = std::move(timer)]() { ADD_FAILURE() << "Queued task ran during teardown"; }));
  EXPECT_TRUE(ctrl_worker.has_pending_tasks());
}

TEST_F(ue_deterministic_test, services_control_while_rt_task_redefers_itself)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  bool     ctrl_ran = false;
  unsigned rt_runs  = 0;

  std::function<void()> retry_rt = [&]() {
    // Fail promptly if an unfair drain runs the RT worker repeatedly.
    ASSERT_LE(++rt_runs, 2U);
    if (not ctrl_ran) {
      ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));
    }
  };
  ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));
  ASSERT_TRUE(ctrl_worker.defer([&]() { ctrl_ran = true; }));

  run_pending();

  EXPECT_TRUE(ctrl_ran);
  EXPECT_EQ(rt_runs, 2U);
  EXPECT_FALSE(rt_worker.has_pending_tasks());
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
}

TEST_F(ue_deterministic_test, drains_workers_on_the_final_round)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  unsigned              runs_left = 100'000;
  std::function<void()> retry_rt  = [&]() {
    if (--runs_left != 0) {
      ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));
    }
  };
  ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));

  run_pending();

  EXPECT_EQ(runs_left, 0U);
  EXPECT_FALSE(rt_worker.has_pending_tasks());
}

TEST_F(ue_deterministic_test, reports_when_workers_do_not_drain_within_the_round_limit)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  // A finite retry budget keeps the test bounded even without the fixture's round limit.
  unsigned              retries_left = 200'000;
  std::function<void()> retry_rt     = [&]() {
    if (--retries_left != 0) {
      ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));
    }
  };
  ASSERT_TRUE(rt_worker.defer(std::ref(retry_rt)));

  EXPECT_NONFATAL_FAILURE(run_pending(), "Worker queues did not drain");
  EXPECT_TRUE(rt_worker.has_pending_tasks());
  stop_workers();
}

class ue_deterministic_extensions_test : public ue_deterministic_test
{
protected:
  ~ue_deterministic_extensions_test() override { stop_workers(); }

  void SetUp() override { add_worker(extra_worker); }

  void on_tick() override
  {
    hook_ticks.push_back(timers.now());
    ASSERT_TRUE(extra_worker.defer([this]() { task_ticks.push_back(timers.now()); }));
  }

  manual_task_worker        extra_worker{8, false, true};
  std::vector<tick_point_t> hook_ticks;
  std::vector<tick_point_t> task_ticks;
};

TEST_F(ue_deterministic_extensions_test, runs_tick_hook_and_extra_worker_for_unsigned_milliseconds)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  advance_ms(2U);

  EXPECT_EQ(hook_ticks, (std::vector<tick_point_t>{1, 2}));
  EXPECT_EQ(task_ticks, hook_ticks);
  EXPECT_FALSE(extra_worker.has_pending_tasks());
}

TEST_F(ue_deterministic_extensions_test, runs_tick_hook_and_extra_worker_for_chrono_milliseconds)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  ASSERT_TRUE(extra_worker.defer([this]() {
    EXPECT_EQ(timers.now(), 1U);
    EXPECT_TRUE(hook_ticks.empty());
  }));

  advance_ms(2ms);

  EXPECT_EQ(hook_ticks, (std::vector<tick_point_t>{1, 2}));
  EXPECT_EQ(task_ticks, hook_ticks);
  EXPECT_FALSE(extra_worker.has_pending_tasks());
}

TEST_F(ue_deterministic_extensions_test, leaves_work_pending_for_nonpositive_durations)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  ASSERT_TRUE(extra_worker.defer([this]() { task_ticks.push_back(timers.now()); }));

  advance_ms(0ms);
  advance_ms(-1ms);

  EXPECT_EQ(timers.now(), 0U);
  EXPECT_TRUE(hook_ticks.empty());
  EXPECT_TRUE(task_ticks.empty());
  EXPECT_TRUE(extra_worker.has_pending_tasks());

  run_pending();
  EXPECT_EQ(task_ticks, (std::vector<tick_point_t>{0}));
}

TEST_F(ue_deterministic_extensions_test, stops_all_registered_workers)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-11");

  for (auto* worker : {&rt_worker, &ctrl_worker, &extra_worker}) {
    ASSERT_TRUE(worker->defer([]() { ADD_FAILURE() << "Queued task ran while stopping workers"; }));
  }

  stop_workers();

  for (auto* worker : {&rt_worker, &ctrl_worker, &extra_worker}) {
    EXPECT_TRUE(worker->is_stopped());
    EXPECT_FALSE(worker->has_pending_tasks());
  }
}
