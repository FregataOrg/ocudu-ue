// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_thread_executor_mapper.h"
#include "ocudu/adt/byte_buffer_recycler.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/ue/rlc/ue_rlc_factory.h"
#include "ocudu/ue/stack/ue_slot_timer.h"
#include <algorithm>
#include <array>
#include <future>
#include <thread>
#include <utility>
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

/// Submits work from the test thread and waits for it to complete.
void run_on(task_executor& executor, unique_task task)
{
  std::packaged_task<void()> work(std::move(task));
  auto                       done = work.get_future();
  if (!executor.defer(std::move(work))) {
    report_fatal_error("Could not enqueue test task");
  }
  done.wait();
}

class rlc_rx_capture final : public rlc_rx_upper_layer_data_notifier,
                             public rlc_tx_upper_layer_data_notifier,
                             public rlc_tx_upper_layer_control_notifier,
                             public rlc_tx_lower_layer_notifier
{
public:
  void on_new_sdu(byte_buffer_chain sdu) override { sdus.push_back(std::move(sdu)); }
  void on_transmitted_sdu(uint32_t, uint32_t) override {}
  void on_delivered_sdu(uint32_t) override {}
  void on_retransmitted_sdu(uint32_t) override {}
  void on_delivered_retransmitted_sdu(uint32_t) override {}
  void on_protocol_failure(rb_id_t) override { ADD_FAILURE() << "Unexpected RLC protocol failure"; }
  void on_max_retx(rb_id_t) override { ADD_FAILURE() << "Unexpected RLC retransmission limit"; }
  void on_buffer_state_update(const rlc_buffer_state&) override {}

  std::vector<byte_buffer_chain> sdus;
};

} // namespace

TEST(ue_executor_threading_test, dispatches_between_rt_and_ue_strand)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  ue_thread_executor_mapper mapper;
  ue_executor_mapper&       executors = mapper;
  auto&                     rt        = executors.rt_executor();
  auto&                     ctrl      = executors.ctrl_executor();
  auto&                     ul        = executors.ul_data_executor();
  auto&                     dl        = executors.dl_data_executor();
  timer_manager             timers;
  const slot_point          epoch{subcarrier_spacing::kHz15, 0};
  ue_slot_timer             clock{epoch, timers, ctrl};

  using event = std::pair<unsigned, std::thread::id>;
  std::vector<event> trace;
  trace.reserve(5);

  run_on(ctrl, [&]() {
    trace.emplace_back(1, std::this_thread::get_id());
    EXPECT_TRUE(rt.defer([&]() {
      trace.emplace_back(2, std::this_thread::get_id());
      clock.on_slot_indication(epoch + 1);
      EXPECT_TRUE(dl.defer([&]() {
        trace.emplace_back(3, std::this_thread::get_id());
        EXPECT_EQ(timers.now(), 1U);
        EXPECT_TRUE(ul.defer([&]() { trace.emplace_back(5, std::this_thread::get_id()); }));
        EXPECT_TRUE(ctrl.defer([&]() { trace.emplace_back(4, std::this_thread::get_id()); }));
      }));
    }));
  });
  run_on(rt, []() {});
  run_on(dl, []() {});
  mapper.stop();

  ASSERT_EQ(trace.size(), 5U);
  const auto ue_thread = trace[0].second;
  const auto rt_thread = trace[1].second;
  EXPECT_NE(rt_thread, ue_thread);
  EXPECT_NE(rt_thread, std::this_thread::get_id());
  EXPECT_NE(ue_thread, std::this_thread::get_id());
  const std::vector<event> expected{{1, ue_thread}, {2, rt_thread}, {3, ue_thread}, {4, ue_thread}, {5, ue_thread}};
  EXPECT_EQ(trace, expected);
}

TEST(ue_executor_threading_test, serializes_rlc_rx_reassembly_expiry_and_stop)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-02");

  // TS 38.322, Section 6.2.2.4, defines the 12-bit header. Supply complete SDUs with the poll bit clear.
  constexpr uint8_t                          last_sn = 13;
  std::array<byte_buffer_slice, last_sn + 1> pdus;
  for (uint8_t sn = 0; sn <= last_sn; ++sn) {
    auto pdu = byte_buffer_slice::create({0x80, sn, sn, 0xa5});
    ASSERT_TRUE(pdu.has_value());
    pdus[sn] = std::move(*pdu);
  }

  ue_thread_executor_mapper mapper;
  auto&                     rt   = mapper.rt_executor();
  auto&                     ctrl = mapper.ctrl_executor();
  auto&                     dl   = mapper.dl_data_executor();
  timer_manager             timers;
  const slot_point          epoch{subcarrier_spacing::kHz15, 0};
  ue_slot_timer             clock{epoch, timers, ctrl};
  byte_buffer_recycler      recycler{mapper.rlc_cleanup_executor(), 32, ocudulog::fetch_basic_logger("RLC")};
  rlc_rx_capture            capture;
  const rlc_config          config{
               .mode = rlc_mode::am,
               .am = {.rx = {.sn_field_length = rlc_am_sn_size::size12bits, .t_reassembly = 5, .t_status_prohibit = 0},
                      .tx = {.sn_field_length  = rlc_am_sn_size::size12bits,
                             .pdcp_sn_len      = pdcp_sn_size::size12bits,
                             .t_poll_retx      = 20,
                             .max_retx_thresh  = 4,
                             .poll_pdu         = -1,
                             .poll_byte        = -1,
                             .queue_size       = 16,
                             .queue_size_bytes = 4096}}};
  auto bearer = create_ue_rlc_entity({.rb_id         = drb_id_t::drb1,
                                      .config        = config,
                                      .rx_upper_dn   = &capture,
                                      .tx_upper_dn   = &capture,
                                      .tx_upper_cn   = &capture,
                                      .tx_lower_dn   = &capture,
                                      .timers        = &timers,
                                      .rt_executor   = &rt,
                                      .ctrl_executor = &ctrl,
                                      .pdu_recycler  = &recycler});
  ASSERT_NE(bearer, nullptr);

  bool   ingress_open      = true;
  size_t received_tasks    = 0;
  size_t stale_tasks       = 0;
  size_t delivered_at_stop = 0;

  auto enqueue_rx = [&](byte_buffer_slice pdu) {
    EXPECT_TRUE(dl.defer([&, pdu = std::move(pdu)]() mutable {
      ++received_tasks;
      if (ingress_open) {
        bearer->get_rx_lower_layer_interface()->handle_pdu(std::move(pdu));
      } else {
        ++stale_tasks;
      }
    }));
  };

  // TS 38.322, Sections 5.2.3.2.3 and 5.2.3.2.4, start t-Reassembly on the gap at SN 1.
  run_on(rt, [&]() {
    enqueue_rx(std::move(pdus[0]));
    enqueue_rx(byte_buffer_slice{pdus[2]});
  });
  run_on(dl, [&]() { EXPECT_EQ(capture.sdus.size(), 2U); });

  std::array<uint8_t, 16> status{};
  auto*                   tx = bearer->get_tx_lower_layer_interface();
  run_on(rt, [&]() {
    EXPECT_EQ(tx->pull_pdu(status), 0U);
    enqueue_rx(std::move(pdus[2]));
    clock.on_slot_indication(epoch + 5);
    enqueue_rx(std::move(pdus[4]));
  });
  run_on(dl, [&]() { EXPECT_EQ(capture.sdus.size(), 3U); });

  // TS 38.322, Sections 5.3.4 and 6.2.2.5, report SN 1 missing with ACK_SN 3 after expiry.
  const std::array<uint8_t, 5> expected_status{0x00, 0x03, 0x80, 0x00, 0x10};
  run_on(rt, [&]() {
    EXPECT_EQ(tx->pull_pdu(status), expected_status.size());
    EXPECT_TRUE(std::equal(expected_status.begin(), expected_status.end(), status.begin()));
  });

  // The next expiry can run ahead of stop or be cancelled by stop while ingress work is pending.
  run_on(rt, [&]() {
    for (uint8_t sn = 5; sn < last_sn; ++sn) {
      enqueue_rx(std::move(pdus[sn]));
      clock.on_slot_indication(epoch + sn + 1);
      if (sn <= 9) {
        // The lower side keeps pulling until the stop request. The STATUS PDU of the second expiry may or may not be
        // ready, so only the bound is invariant.
        EXPECT_LE(tx->pull_pdu(status), status.size());
      }
      if (sn == 9) {
        EXPECT_TRUE(ctrl.defer([&]() {
          ingress_open = false;
          bearer->stop();
          delivered_at_stop = capture.sdus.size();
        }));
      }
    }
  });
  run_on(dl, []() {});

  // Order this RT task after RLC's lower-side stop, then drain teardown ticks and stale ingress.
  run_on(rt, [&]() {
    enqueue_rx(std::move(pdus[last_sn]));
    clock.on_slot_indication(epoch + 30);
  });
  run_on(dl, []() {});

  run_on(ctrl, [&]() {
    EXPECT_EQ(timers.nof_running_timers(), 0U);
    bearer.reset();
  });
  run_on(rt, [&]() { clock.on_slot_indication(epoch + 31); });
  run_on(ctrl, []() {});
  mapper.stop();

  EXPECT_EQ(received_tasks, 13U);
  EXPECT_GT(stale_tasks, 0U);
  EXPECT_EQ(capture.sdus.size(), delivered_at_stop);
  EXPECT_EQ(timers.now(), 31U);
  EXPECT_EQ(timers.nof_timers(), 0U);

  // AM delivers complete SDUs as they arrive. With these inputs the delivered SDUs form an ordered prefix.
  const std::array<uint8_t, 12> expected_sns{0, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13};
  ASSERT_GE(capture.sdus.size(), 3U);
  ASSERT_LT(capture.sdus.size(), expected_sns.size());
  for (size_t i = 0; i < capture.sdus.size(); ++i) {
    const std::array<uint8_t, 2> expected_sdu{expected_sns[i], 0xa5};
    const auto&                  sdu = capture.sdus[i];
    EXPECT_TRUE(std::equal(sdu.begin(), sdu.end(), expected_sdu.begin(), expected_sdu.end()));
  }
}
