// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_manual_executor_mapper.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include "ocudu/ue/stack/ue_slot_timer.h"
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

class ue_executor_mapper_test : public ue_deterministic_test
{
protected:
  ~ue_executor_mapper_test() override { stop_workers(); }

  void SetUp() override
  {
    add_worker(mapper.crypto_executor());
    add_worker(mapper.io_executor());
  }

  void indicate_slot(ue_slot_timer& clock, slot_point slot)
  {
    ASSERT_TRUE(executors.rt_executor().defer([&clock, slot]() { clock.on_slot_indication(slot); }));
    ASSERT_TRUE(rt_worker.try_run_next());
  }

  ue_manual_executor_mapper mapper{rt_worker, ctrl_worker};
  ue_executor_mapper&       executors = mapper;
};

} // namespace

TEST_F(ue_executor_mapper_test, maps_control_and_data_lanes_to_one_worker)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  EXPECT_EQ(&executors.rt_executor(), &rt_worker);
  EXPECT_EQ(&executors.rlc_cleanup_executor(), &executors.ctrl_executor());

  std::vector<unsigned> order;
  ASSERT_TRUE(executors.dl_data_executor().defer([&]() { order.push_back(3); }));
  ASSERT_TRUE(executors.ul_data_executor().defer([&]() { order.push_back(2); }));
  ASSERT_TRUE(executors.ctrl_executor().defer([&]() { order.push_back(1); }));
  ASSERT_TRUE(executors.crypto_executor().defer([&]() { order.push_back(4); }));
  ASSERT_TRUE(executors.io_executor().defer([&]() { order.push_back(5); }));

  EXPECT_TRUE(order.empty());
  EXPECT_FALSE(rt_worker.has_pending_tasks());
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(order, (std::vector<unsigned>{1, 2, 3}));
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());

  run_pending();
  EXPECT_EQ(order, (std::vector<unsigned>{1, 2, 3, 4, 5}));
}

TEST_F(ue_executor_mapper_test, completes_rt_reconfiguration_back_on_control)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  bool applied   = false;
  bool completed = false;
  ASSERT_TRUE(executors.ctrl_executor().defer([&]() {
    ASSERT_TRUE(executors.rt_executor().defer([&]() {
      applied = true;
      ASSERT_TRUE(executors.ctrl_executor().defer([&]() { completed = applied; }));
      EXPECT_FALSE(completed);
    }));
    EXPECT_FALSE(applied);
  }));

  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_FALSE(applied);
  EXPECT_FALSE(completed);

  ASSERT_TRUE(rt_worker.try_run_next());
  EXPECT_TRUE(applied);
  EXPECT_FALSE(completed);

  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_TRUE(completed);
  EXPECT_FALSE(rt_worker.has_pending_tasks());
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
}

TEST_F(ue_executor_mapper_test, counts_elapsed_subframes_at_15_khz)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  // TS 38.211, Sections 4.3.1 and 4.3.2, assign one slot per millisecond at 15 kHz.
  const slot_point epoch{subcarrier_spacing::kHz15, NOF_SFNS - 1, 8};
  ue_slot_timer    clock{epoch, timers, executors.ctrl_executor()};

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 1));
  EXPECT_EQ(timers.now(), 0U);
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 1U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 3));
  EXPECT_EQ(timers.now(), 1U);
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 3U);
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
}

TEST_F(ue_executor_mapper_test, counts_a_skipped_boundary_at_30_khz)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  // TS 38.211, Sections 4.3.1 and 4.3.2, assign two slots per millisecond at 30 kHz.
  const slot_point epoch{subcarrier_spacing::kHz30, 0};
  ue_slot_timer    clock{epoch, timers, executors.ctrl_executor()};

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 1));
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
  EXPECT_EQ(timers.now(), 0U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 3));
  EXPECT_EQ(timers.now(), 0U);
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 1U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 4));
  EXPECT_EQ(timers.now(), 1U);
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 2U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 4));
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 5));
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());
  EXPECT_EQ(timers.now(), 2U);
}

TEST_F(ue_executor_mapper_test, counts_30_khz_boundaries_across_sfn_wrap_and_ignores_backward_slots)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  const slot_point epoch{subcarrier_spacing::kHz30, NOF_SFNS - 1, 18};
  ue_slot_timer    clock{epoch, timers, executors.ctrl_executor()};

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 3));
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 1U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 1));
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 4));
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 2U);
}

TEST_F(ue_executor_mapper_test, retries_elapsed_ticks_when_control_is_full)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  manual_task_worker limited_ctrl{1, false, true};
  const slot_point   epoch{subcarrier_spacing::kHz30, 0};
  ue_slot_timer      clock{epoch, timers, limited_ctrl};

  ASSERT_TRUE(limited_ctrl.defer([]() {}));
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 2));
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 4));
  EXPECT_EQ(timers.now(), 0U);
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_FALSE(limited_ctrl.has_pending_tasks());

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 4));
  EXPECT_EQ(timers.now(), 0U);
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_EQ(timers.now(), 2U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 6));
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_EQ(timers.now(), 3U);
}

TEST_F(ue_executor_mapper_test, preserves_counted_ticks_across_a_numerology_change)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  manual_task_worker limited_ctrl{1, false, true};
  const slot_point   old_epoch{subcarrier_spacing::kHz30, NOF_SFNS - 1, 14};
  const slot_point   new_epoch{subcarrier_spacing::kHz15, 21, 0};
  ue_slot_timer      clock{old_epoch, timers, limited_ctrl};

  // One tick is queued and one is pending at the discontinuity, with half a millisecond left over.
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, old_epoch + 2));
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, old_epoch + 5));
  ASSERT_TRUE(executors.rt_executor().defer([&]() { clock.reset_epoch(new_epoch); }));
  ASSERT_TRUE(rt_worker.try_run_next());
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_EQ(timers.now(), 1U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, new_epoch));
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_EQ(timers.now(), 2U);

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, new_epoch + 1));
  ASSERT_TRUE(limited_ctrl.try_run_next());
  EXPECT_EQ(timers.now(), 3U);
}

TEST_F(ue_executor_mapper_test, drops_the_old_partial_subframe_at_a_new_epoch)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  const slot_point old_epoch{subcarrier_spacing::kHz30, 0};
  const slot_point new_epoch{subcarrier_spacing::kHz30, 21, 0};
  ue_slot_timer    clock{old_epoch, timers, executors.ctrl_executor()};

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, old_epoch + 1));
  ASSERT_TRUE(executors.rt_executor().defer([&]() { clock.reset_epoch(new_epoch); }));
  ASSERT_TRUE(rt_worker.try_run_next());
  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, new_epoch + 1));
  EXPECT_FALSE(ctrl_worker.has_pending_tasks());

  ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, new_epoch + 2));
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 1U);
}

TEST_F(ue_executor_mapper_test, deferred_ticks_outlive_the_slot_timer)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  const slot_point epoch{subcarrier_spacing::kHz15, 0};
  {
    ue_slot_timer clock{epoch, timers, executors.ctrl_executor()};
    ASSERT_NO_FATAL_FAILURE(indicate_slot(clock, epoch + 3));
  }

  EXPECT_EQ(timers.now(), 0U);
  ASSERT_TRUE(ctrl_worker.try_run_next());
  EXPECT_EQ(timers.now(), 3U);
}
