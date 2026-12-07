// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ocudu/support/executors/strand_executor.h"
#include "ocudu/support/executors/task_worker.h"
#include <array>
#include <chrono>
#include <future>
#include <thread>
#include <utility>
#include <vector>

using namespace ocudu;
using namespace std::chrono_literals;

TEST(ue_executor_threading_test, dispatches_between_rt_and_ue_strand)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  using event = std::pair<unsigned, std::thread::id>;

  std::promise<void> completion;
  auto               done = completion.get_future();
  std::vector<event> trace;
  trace.reserve(5);

  task_worker                          rt_worker{"ue_rt_test", 16};
  task_worker                          ue_worker{"ue_strand_test", 16};
  auto                                 rt = make_task_executor(rt_worker);
  auto                                 ue = make_task_executor(ue_worker);
  const std::array                     lane_queues{concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, 16},
                               concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, 16},
                               concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, 16}};
  priority_task_strand<task_executor*> strand(&ue, lane_queues);
  auto                                 lanes = strand.get_executors();
  auto&                                ctrl  = lanes[0];
  auto&                                ul    = lanes[1];
  auto&                                dl    = lanes[2];

  const auto rt_thread = rt_worker.get_id();
  const auto ue_thread = ue_worker.get_id();
  EXPECT_NE(rt_thread, ue_thread);
  EXPECT_NE(rt_thread, std::this_thread::get_id());
  EXPECT_NE(ue_thread, std::this_thread::get_id());

  const bool submitted = ctrl.defer([&]() {
    trace.emplace_back(1, std::this_thread::get_id());
    ASSERT_TRUE(rt.defer([&]() {
      trace.emplace_back(2, std::this_thread::get_id());
      ASSERT_TRUE(dl.defer([&]() {
        trace.emplace_back(3, std::this_thread::get_id());
        ASSERT_TRUE(ul.defer([&]() {
          trace.emplace_back(5, std::this_thread::get_id());
          completion.set_value();
        }));
        ASSERT_TRUE(ctrl.defer([&]() { trace.emplace_back(4, std::this_thread::get_id()); }));
      }));
    }));
  });

  const auto status = submitted ? done.wait_for(5s) : std::future_status::timeout;
  rt_worker.stop();
  ue_worker.stop();

  ASSERT_TRUE(submitted);
  ASSERT_EQ(status, std::future_status::ready);
  const std::vector<event> expected{{1, ue_thread}, {2, rt_thread}, {3, ue_thread}, {4, ue_thread}, {5, ue_thread}};
  EXPECT_EQ(trace, expected);
}
