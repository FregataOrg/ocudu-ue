// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "test_helpers.h"
#include "ocudu/gateways/udp_network_gateway.h"
#include "ocudu/gateways/udp_network_gateway_factory.h"
#include "ocudu/support/executors/manual_task_worker.h"

using namespace ocudu;

constexpr uint32_t pool_size = 128;

class udp_pool_network_gateway_tester : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ocudulog::fetch_basic_logger("TEST").set_level(ocudulog::basic_levels::debug);
    ocudulog::init();

    // init GW logger
    ocudulog::fetch_basic_logger("UDP-GW", false).set_level(ocudulog::basic_levels::debug);
    ocudulog::fetch_basic_logger("UDP-GW", false).set_hex_dump_max_size(100);

    tx_sock_fd = unique_fd{::socket(AF_INET, SOCK_DGRAM, 0)};
    ASSERT_TRUE(tx_sock_fd.is_open());

    sockaddr_in tx_addr = {};
    tx_addr.sin_family  = AF_INET;
    tx_addr.sin_port    = ::htons(0);

    ASSERT_EQ(::inet_pton(AF_INET, client_address_v4.data(), &tx_addr.sin_addr), 1);
    ASSERT_EQ(::bind(tx_sock_fd.value(), (sockaddr*)&tx_addr, sizeof(tx_addr)), 0);
  }

  void TearDown() override
  {
    // flush logger after each test
    ocudulog::flush();

    stop_token.store(true, std::memory_order_relaxed);
    if (rx_thread.joinable()) {
      rx_thread.join();
    }
  }

  void create_and_bind(udp_network_gateway_config server_config)
  {
    server =
        create_udp_network_gateway({std::move(server_config), server_data_notifier, io_tx_executor, io_tx_executor});
    ASSERT_NE(server, nullptr);
    ASSERT_TRUE(server->create_and_bind());
    // An unsubscribed gateway does not own its socket's lifetime.
    server_socket = unique_fd{server->get_socket_fd()};
  }

  // spawn a thread to receive data
  void start_receive_thread()
  {
    rx_thread = std::thread([this]() {
      stop_token.store(false);
      while (not stop_token.load(std::memory_order_relaxed)) {
        // call receive() on socket
        server->receive();

        std::this_thread::sleep_for(std::chrono::microseconds(100));
      }
    });
  }

  void send_to_server(const std::string& dest_addr, uint16_t port, span<const uint8_t> payload)
  {
    in_addr          inaddr_v4    = {};
    in6_addr         inaddr_v6    = {};
    sockaddr_storage addr_storage = {};

    if (inet_pton(AF_INET, dest_addr.c_str(), &inaddr_v4) == 1) {
      sockaddr_in* tmp = (sockaddr_in*)&addr_storage;
      tmp->sin_family  = AF_INET;
      tmp->sin_addr    = inaddr_v4;
      tmp->sin_port    = htons(port);
    } else if (inet_pton(AF_INET6, dest_addr.c_str(), &inaddr_v6) == 1) {
      sockaddr_in6* tmp = (sockaddr_in6*)&addr_storage;
      tmp->sin6_family  = AF_INET6;
      tmp->sin6_addr    = inaddr_v6;
      tmp->sin6_port    = htons(port);
    } else {
      FAIL();
    }

    ASSERT_EQ(::sendto(tx_sock_fd.value(),
                       payload.data(),
                       payload.size(),
                       0,
                       reinterpret_cast<const struct sockaddr*>(&addr_storage),
                       sizeof(addr_storage)),
              static_cast<ssize_t>(payload.size()));
  }

  dummy_network_gateway_control_notifier server_control_notifier;
  dummy_network_gateway_control_notifier client_control_notifier;

  dummy_network_gateway_data_notifier_with_src_addr server_data_notifier;
  dummy_network_gateway_data_notifier_with_src_addr client_data_notifier;

  unique_fd                            server_socket;
  std::unique_ptr<udp_network_gateway> server;

  manual_task_worker io_tx_executor{128};

  std::string server_address_v4 = "127.0.0.1";
  std::string client_address_v4 = "127.0.1.1";

private:
  std::thread       rx_thread;
  std::atomic<bool> stop_token = {false};
  unique_fd tx_sock_fd; // we use a normal socket for transmission of packets instead of another UDP GW, to avoid having
                        // to use byte buffers for TX and having multiple threads allocating from the buffer pool
};

TEST_F(udp_pool_network_gateway_tester, when_config_valid_then_trx_succeeds)
{
  // create server config
  udp_network_gateway_config server_config;
  server_config.bind_address             = server_address_v4;
  server_config.bind_port                = 0;
  server_config.non_blocking_mode        = false;
  server_config.pool_occupancy_threshold = 0.5;

  ASSERT_NO_FATAL_FAILURE(create_and_bind(server_config));

  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  start_receive_thread();

  const std::array<uint8_t, 16> payload{};

  unsigned                 n_pdus = 64;
  std::vector<byte_buffer> pdu_list;
  for (unsigned i = 0; i < n_pdus; i++) {
    ASSERT_NO_FATAL_FAILURE(send_to_server(server_address_v4, server_port.value(), payload));
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());

    pdu_list.push_back(std::move(rx_pdu.value())); // move pdus to keep pool full
  }

  ASSERT_NO_FATAL_FAILURE(send_to_server(server_address_v4, server_port.value(), payload));
  // No PDU expected
  expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking(std::chrono::milliseconds(200));
  ASSERT_FALSE(rx_pdu.has_value()); // should not have been received

  // The PDU dropped due to pool depletion is counted.
  udp_network_gateway_metrics m = server->get_metrics();
  EXPECT_EQ(m.nof_rx_pdus, n_pdus);
  EXPECT_EQ(m.nof_rx_bytes, n_pdus * 16);
  EXPECT_GE(m.nof_rx_dropped_pdus, 1);
}

TEST_F(udp_pool_network_gateway_tester,
       partial_allocation_failure_discards_packet_and_recovers_without_pool_guard_interference)
{
  udp_network_gateway_config config;
  config.bind_address             = server_address_v4;
  config.bind_port                = 0;
  config.non_blocking_mode        = true;
  config.rx_max_mmsg              = 1;
  config.pool_occupancy_threshold = 1.0;
  ASSERT_NO_FATAL_FAILURE(create_and_bind(config));
  auto server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());

  std::array<uint8_t, 9000> payload{};
  payload.fill(0x73);
  auto receive = [&](size_t size) {
    ASSERT_NO_FATAL_FAILURE(send_to_server(server_address_v4, server_port.value(), {payload.data(), size}));
    server->receive();
  };

  std::vector<byte_buffer> held_buffers;
  for (size_t i = 0; i != get_byte_buffer_segment_pool_capacity(); ++i) {
    auto pdu = byte_buffer::create({0x11});
    if (not pdu.has_value()) {
      break;
    }
    held_buffers.push_back(std::move(pdu.value()));
  }
  ASSERT_FALSE(byte_buffer::create({0x11}).has_value());
  ASSERT_FALSE(held_buffers.empty());
  held_buffers.pop_back();

  // One free segment passes the occupancy guard but cannot hold this multi-segment packet.
  ASSERT_NO_FATAL_FAILURE(receive(payload.size()));
  EXPECT_TRUE(server_data_notifier.empty());
  ASSERT_NO_FATAL_FAILURE(receive(1));
  ASSERT_FALSE(server_data_notifier.empty());
  {
    auto pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(pdu.has_value());
    ASSERT_EQ(pdu.value().length(), 1);
    EXPECT_EQ(pdu.value()[0], payload[0]);
  }

  held_buffers.clear();
  ASSERT_NO_FATAL_FAILURE(receive(payload.size()));
  ASSERT_FALSE(server_data_notifier.empty());
  auto pdu = server_data_notifier.get_rx_pdu_blocking();
  ASSERT_TRUE(pdu.has_value());
  span<const uint8_t> expected(payload.data(), payload.size());
  EXPECT_EQ(pdu.value(), expected);
}

int main(int argc, char** argv)
{
  init_byte_buffer_segment_pool(pool_size);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
