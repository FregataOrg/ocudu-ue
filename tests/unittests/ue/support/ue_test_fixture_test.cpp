// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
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
  ASSERT_TRUE(ctrl_worker.defer([timer = std::move(timer)]() { ADD_FAILURE() << "Queued task ran during teardown"; }));
  EXPECT_TRUE(ctrl_worker.has_pending_tasks());
}
