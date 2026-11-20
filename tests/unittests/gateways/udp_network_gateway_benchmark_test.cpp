// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/benchmarks/gateways/udp_network_gateway_benchmark_helpers.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include <future>
#include <gtest/gtest.h>
#include <unistd.h>

using namespace ocudu;
using namespace std::chrono;

TEST(udp_benchmark_address_test, parses_ipv4_and_ipv6_destinations)
{
  sockaddr_storage v4 = to_sockaddr_storage("127.0.0.1", 1234);
  ASSERT_EQ(v4.ss_family, AF_INET);
  EXPECT_EQ(ntohs(reinterpret_cast<const sockaddr_in*>(&v4)->sin_port), 1234);

  sockaddr_storage v6 = to_sockaddr_storage("::1", 1234);
  ASSERT_EQ(v6.ss_family, AF_INET6);
  EXPECT_EQ(ntohs(reinterpret_cast<const sockaddr_in6*>(&v6)->sin6_port), 1234);

  EXPECT_EQ(to_sockaddr_storage("not-an-address", 1234).ss_family, AF_UNSPEC);
}

TEST(udp_benchmark_test, single_callback_has_no_observation_span)
{
  dummy_network_gateway_data_notifier_with_src_addr collector{0, 1, 37};
  collector.on_new_pdu(make_tx_byte_buffer(37), sockaddr_storage{});
  EXPECT_EQ(collector.get_n_pdus(), 1);
  EXPECT_EQ(collector.get_rx_bytes(), 37);
  EXPECT_EQ(collector.get_t_rx(), microseconds::zero());
}

TEST(udp_benchmark_pacer_test, deadlines_do_not_accumulate_wakeup_delay)
{
  const steady_clock::time_point start{};
  udp_benchmark_pacer            pacer{1000, start};

  EXPECT_EQ(pacer.next_deadline(10, start), start + milliseconds(10));
  EXPECT_EQ(pacer.next_deadline(10, start + milliseconds(11)), start + milliseconds(20));
  EXPECT_EQ(pacer.next_deadline(10, start + milliseconds(21)), start + milliseconds(30));
}

TEST(udp_benchmark_pacer_test, late_sender_does_not_accumulate_catchup_bursts)
{
  const steady_clock::time_point start{};
  udp_benchmark_pacer            pacer{1000, start};

  EXPECT_EQ(pacer.next_deadline(10, start), start + milliseconds(10));
  EXPECT_EQ(pacer.next_deadline(10, start + milliseconds(100)), start + milliseconds(100));
  EXPECT_EQ(pacer.next_deadline(10, start + milliseconds(100)), start + milliseconds(110));
}

TEST(udp_benchmark_pacer_test, final_partial_burst_has_proportional_time)
{
  const steady_clock::time_point start{};
  udp_benchmark_pacer            pacer{1000, start};

  EXPECT_EQ(pacer.next_deadline(10, start), start + milliseconds(10));
  EXPECT_EQ(pacer.next_deadline(3, start + milliseconds(10)), start + milliseconds(13));
}

TEST(udp_benchmark_activity_test, startup_deadline_begins_when_waiting_starts)
{
  udp_benchmark_activity         activity;
  const steady_clock::time_point wait_started{seconds(10)};
  EXPECT_EQ(activity.deadline(wait_started, milliseconds(10), milliseconds(200)), wait_started + milliseconds(200));
}

TEST(udp_benchmark_activity_test, late_receive_extends_observation_window)
{
  const steady_clock::time_point start{};
  udp_benchmark_activity         activity;
  activity.observe(start + milliseconds(10));
  EXPECT_EQ(activity.deadline(start, milliseconds(10), milliseconds(200)), start + milliseconds(20));
  activity.observe(start + milliseconds(19));
  EXPECT_EQ(activity.deadline(start, milliseconds(10), milliseconds(200)), start + milliseconds(29));
}

TEST(udp_benchmark_activity_test, sender_completion_keeps_drain_window_open)
{
  const steady_clock::time_point start{};
  udp_benchmark_activity         activity;
  activity.observe(start);
  const auto wait_started = start + milliseconds(100);
  EXPECT_EQ(activity.deadline(wait_started, milliseconds(10), milliseconds(200)), wait_started + milliseconds(10));
}

TEST(udp_benchmark_activity_test, startup_timeout_does_not_cut_short_active_reception)
{
  const steady_clock::time_point start{};
  udp_benchmark_activity         activity;
  activity.observe(start + milliseconds(195));
  EXPECT_EQ(activity.deadline(start, milliseconds(10), milliseconds(200)), start + milliseconds(205));
}

TEST(udp_benchmark_activity_test, paced_burst_gaps_keep_observation_window_open)
{
  const steady_clock::time_point start{};
  const auto                     quiet = effective_udp_benchmark_quiet(milliseconds(100), 10, 10);
  udp_benchmark_activity         activity;
  activity.observe(start);
  EXPECT_GT(activity.deadline(start, quiet, milliseconds(200)), start + seconds(1));
  activity.observe(start + seconds(1));
  EXPECT_GT(activity.deadline(start, quiet, milliseconds(200)), start + seconds(2));
}

TEST(udp_benchmark_activity_test, configured_quiet_window_is_not_shortened_by_pacing)
{
  EXPECT_EQ(effective_udp_benchmark_quiet(milliseconds(250), 0, 1), milliseconds(250));
  EXPECT_EQ(effective_udp_benchmark_quiet(milliseconds(250), 1000, 1), milliseconds(250));
}

TEST(udp_benchmark_activity_wait_test, no_packet_returns_startup_timeout)
{
  udp_benchmark_activity activity;
  EXPECT_FALSE(activity.wait_for_quiet(milliseconds(0), milliseconds(0)));
}

TEST(udp_benchmark_activity_wait_test, packet_before_wait_is_not_lost)
{
  udp_benchmark_activity activity;
  activity.observe(steady_clock::time_point{});
  EXPECT_TRUE(activity.wait_for_quiet(milliseconds(0), milliseconds(0)));
}

TEST(udp_benchmark_activity_wait_test, receive_during_expiration_check_restarts_quiet_window)
{
  // Keep synthetic deadlines in the past to avoid wall-clock waits.
  udp_benchmark_activity         activity;
  const steady_clock::time_point start        = steady_clock::now() - seconds(1);
  const auto                     quiet        = milliseconds(100);
  const auto                     last_arrival = start + quiet;
  auto                           sampled_time = start - quiet;
  activity.observe(start);

  const bool received = activity.wait_for_quiet(quiet, milliseconds(200), [&]() {
    sampled_time += quiet;
    if (sampled_time == last_arrival) {
      activity.observe(last_arrival);
    }
    return sampled_time;
  });

  EXPECT_TRUE(received);
  EXPECT_GE(sampled_time - last_arrival, quiet);
}

TEST(udp_benchmark_activity_wait_test, first_packet_handoff_is_not_lost)
{
  udp_benchmark_activity activity;
  std::promise<void>     entering_wait;
  auto                   entered = entering_wait.get_future();
  auto                   result  = std::async(std::launch::async, [&]() {
    entering_wait.set_value();
    return activity.wait_for_quiet(milliseconds(0), seconds(10));
  });
  entered.wait();
  activity.observe(steady_clock::time_point{});
  // A liveness guard catches missed notifications without asserting a precise wakeup time.
  EXPECT_EQ(result.wait_for(seconds(5)), std::future_status::ready);
  EXPECT_TRUE(result.get());
}

TEST(udp_benchmark_payload_test, duplicates_do_not_hide_late_missing_ids)
{
  dummy_network_gateway_data_notifier_with_src_addr collector{0, 4, 64};
  for (uint64_t id : {0, 2, 2, 1}) {
    collector.on_new_pdu(make_tx_byte_buffer(64, id), sockaddr_storage{});
  }
  EXPECT_EQ(collector.get_n_pdus(), 4);
  EXPECT_EQ(collector.payload.unique, 3);
  EXPECT_EQ(collector.payload.duplicates, 1);
  EXPECT_EQ(collector.payload.out_of_order, 1);
  EXPECT_EQ(collector.payload.missing(), 1);
  collector.on_new_pdu(make_tx_byte_buffer(64, 3), sockaddr_storage{});
  EXPECT_EQ(collector.get_n_pdus(), 5);
  EXPECT_EQ(collector.payload.missing(), 0);
}

TEST(udp_benchmark_payload_test, invalid_packets_do_not_establish_identity)
{
  udp_benchmark_payload_verifier verifier{5, 64};
  auto                           truncated = make_tx_byte_buffer(64, 0);
  truncated.trim_tail(1);
  verifier.observe(truncated);
  auto corrupted = make_tx_byte_buffer(64, 1);
  corrupted[63] ^= 1;
  verifier.observe(corrupted);
  auto bad_header = make_tx_byte_buffer(64, 2);
  bad_header[8] ^= 1;
  verifier.observe(bad_header);
  verifier.observe(make_tx_byte_buffer(64, 99));
  EXPECT_EQ(verifier.truncated, 1);
  EXPECT_EQ(verifier.corrupted, 3);
  EXPECT_EQ(verifier.unique, 0);
  EXPECT_EQ(verifier.missing(), 5);
}

TEST(udp_benchmark_payload_test, header_only_and_segmented_packets_are_verifiable)
{
  for (unsigned length : {udp_benchmark_header_size, 9100U}) {
    udp_benchmark_payload_verifier verifier{1, length};
    verifier.observe(make_tx_byte_buffer(length, 0));
    EXPECT_EQ(verifier.missing(), 0);
    EXPECT_EQ(verifier.corrupted, 0);
    EXPECT_EQ(verifier.truncated, 0);
  }
}

class udp_benchmark_loss_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ocudulog::init();
    ocudulog::fetch_basic_logger("UDP-GW").set_level(ocudulog::basic_levels::error);
    config.bind_address      = "127.0.0.1";
    config.bind_port         = 0;
    config.non_blocking_mode = true;
  }

  std::unique_ptr<udp_network_gateway> make_gateway(task_executor& executor, udp_network_gateway_metrics& metrics)
  {
    udp_network_gateway_creation_message creation{config, collector, executor, inline_executor};
    creation.metrics = &metrics;
    return create_udp_network_gateway(creation);
  }

  udp_network_gateway_config                        config;
  dummy_network_gateway_data_notifier_with_src_addr collector{0, 3, 64};
  inline_task_executor                              inline_executor;
};

TEST_F(udp_benchmark_loss_test, rejected_send_queue_packets_are_not_socket_sends)
{
  udp_network_gateway_metrics tx;
  udp_network_gateway_metrics rx;
  auto                        receiver = make_gateway(inline_executor, rx);
  ASSERT_TRUE(receiver->create_and_bind());
  unique_fd rx_socket{::dup(receiver->get_socket_fd())};
  config.tx_qsize = 2;
  manual_task_worker held_executor{128, false, true};
  auto               sender = make_gateway(held_executor, tx);
  ASSERT_TRUE(sender->create_and_bind());
  unique_fd  tx_socket{::dup(sender->get_socket_fd())};
  const auto dest = to_sockaddr_storage("127.0.0.1", receiver->get_bind_port().value());
  for (uint64_t id = 0; id != 3; ++id) {
    sender->handle_pdu(make_tx_byte_buffer(64, id), dest);
  }
  held_executor.run_pending_tasks();
  sender->stop();
  receiver->receive();
  EXPECT_EQ(tx.tx_submitted.load(), 3);
  EXPECT_EQ(tx.tx_sent.load(), 2);
  EXPECT_EQ(tx.tx_socket_dropped.load(), 0);
  EXPECT_EQ(rx.rx_delivered.load(), 2);
  EXPECT_EQ(collector.payload.missing(), 1);
  EXPECT_EQ(collector.payload.corrupted, 0);
}

TEST_F(udp_benchmark_loss_test, kernel_overflow_includes_tail_drops_without_later_receive)
{
  udp_network_gateway_metrics tx;
  udp_network_gateway_metrics rx;
  auto                        receiver = make_gateway(inline_executor, rx);
  ASSERT_TRUE(receiver->create_and_bind());
  unique_fd rx_socket{::dup(receiver->get_socket_fd())};
  int       size = 2048;
  ASSERT_EQ(::setsockopt(rx_socket.value(), SOL_SOCKET, SO_RCVBUF, &size, sizeof(size)), 0);
  auto sender = make_gateway(inline_executor, tx);
  ASSERT_TRUE(sender->create_and_bind());
  unique_fd  tx_socket{::dup(sender->get_socket_fd())};
  const auto dest = to_sockaddr_storage("127.0.0.1", receiver->get_bind_port().value());
  for (unsigned i = 0; i != 100; ++i) {
    sender->handle_pdu(make_tx_byte_buffer(64, i), dest);
  }
  const auto dropped = udp_benchmark_kernel_drops(rx_socket.value());
  ASSERT_TRUE(dropped.has_value());
  ASSERT_GT(dropped.value(), 0);
  receiver->receive();
  EXPECT_EQ(tx.tx_sent.load(), 100);
  EXPECT_EQ(rx.rx_delivered.load() + rx.rx_application_dropped.load() + dropped.value(), 100);
  EXPECT_EQ(rx.rx_application_dropped.load(), 0);
}

TEST_F(udp_benchmark_loss_test, application_rejection_is_separate_from_socket_overflow)
{
  udp_network_gateway_metrics tx;
  udp_network_gateway_metrics rx;
  config.pool_occupancy_threshold = 0;
  auto receiver                   = make_gateway(inline_executor, rx);
  ASSERT_TRUE(receiver->create_and_bind());
  unique_fd rx_socket{::dup(receiver->get_socket_fd())};
  auto      sender = make_gateway(inline_executor, tx);
  ASSERT_TRUE(sender->create_and_bind());
  unique_fd  tx_socket{::dup(sender->get_socket_fd())};
  const auto dest = to_sockaddr_storage("127.0.0.1", receiver->get_bind_port().value());
  for (uint64_t id = 0; id != 3; ++id) {
    sender->handle_pdu(make_tx_byte_buffer(64, id), dest);
  }
  receiver->receive();
  EXPECT_EQ(rx.rx_delivered.load(), 0);
  EXPECT_EQ(rx.rx_application_dropped.load(), 3);
  const auto dropped = udp_benchmark_kernel_drops(rx_socket.value());
  ASSERT_TRUE(dropped.has_value());
  EXPECT_EQ(dropped.value(), 0);
  EXPECT_EQ(collector.payload.missing(), 3);
}

TEST_F(udp_benchmark_loss_test, oversized_pdu_counts_itself_and_suffix_as_application_drops)
{
  udp_network_gateway_metrics tx;
  udp_network_gateway_metrics rx;
  auto                        receiver = make_gateway(inline_executor, rx);
  ASSERT_TRUE(receiver->create_and_bind());
  manual_task_worker held_executor{128, false, true};
  auto               sender = make_gateway(held_executor, tx);
  ASSERT_TRUE(sender->create_and_bind());
  const auto dest = to_sockaddr_storage("127.0.0.1", receiver->get_bind_port().value());
  sender->handle_pdu(make_tx_byte_buffer(9101, 0), dest);
  sender->handle_pdu(make_tx_byte_buffer(64, 1), dest);
  held_executor.run_pending_tasks();
  sender->stop();
  receiver->receive();
  EXPECT_EQ(tx.tx_submitted.load(), 2);
  EXPECT_EQ(tx.tx_sent.load(), 0);
  EXPECT_EQ(tx.tx_socket_dropped.load(), 0);
  EXPECT_EQ(tx.tx_application_dropped.load(), 2);
  EXPECT_EQ(rx.rx_delivered.load(), 0);
}

TEST_F(udp_benchmark_loss_test, partial_socket_send_does_not_count_unsent_suffix_as_sent)
{
  udp_network_gateway_metrics tx;
  udp_network_gateway_metrics rx;
  auto                        receiver = make_gateway(inline_executor, rx);
  ASSERT_TRUE(receiver->create_and_bind());
  unique_fd          rx_socket{::dup(receiver->get_socket_fd())};
  manual_task_worker held_executor{128, false, true};
  auto               sender = make_gateway(held_executor, tx);
  ASSERT_TRUE(sender->create_and_bind());
  unique_fd tx_socket{::dup(sender->get_socket_fd())};
  sender->handle_pdu(make_tx_byte_buffer(64, 0), to_sockaddr_storage("127.0.0.1", receiver->get_bind_port().value()));
  sender->handle_pdu(make_tx_byte_buffer(64, 1), sockaddr_storage{});
  held_executor.run_pending_tasks();
  sender->stop();
  receiver->receive();
  EXPECT_EQ(tx.tx_submitted.load(), 2);
  EXPECT_EQ(tx.tx_sent.load(), 1);
  EXPECT_EQ(tx.tx_socket_dropped.load(), 1);
  EXPECT_EQ(rx.rx_delivered.load(), 1);
}
