// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "test_helpers.h"
#include "ocudu/gateways/udp_network_gateway.h"
#include "ocudu/gateways/udp_network_gateway_factory.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include <cerrno>
#include <sys/socket.h>

using namespace ocudu;

class udp_network_gateway_tester : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ocudulog::fetch_basic_logger("TEST").set_level(ocudulog::basic_levels::debug);
    ocudulog::init();

    // init GW logger
    ocudulog::fetch_basic_logger("UDP-GW", false).set_level(ocudulog::basic_levels::debug);
    ocudulog::fetch_basic_logger("UDP-GW", false).set_hex_dump_max_size(100);
  }

  void TearDown() override
  {
    // flush logger after each test
    ocudulog::flush();

    stop_receive_thread();
  }

  void set_config(udp_network_gateway_config server_config, udp_network_gateway_config client_config)
  {
    server =
        create_udp_network_gateway({std::move(server_config), server_data_notifier, io_tx_executor, io_tx_executor});
    ASSERT_NE(server, nullptr);
    client =
        create_udp_network_gateway({std::move(client_config), client_data_notifier, io_tx_executor, io_tx_executor});
    ASSERT_NE(client, nullptr);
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

  void stop_receive_thread()
  {
    stop_token.store(true, std::memory_order_relaxed);
    if (rx_thread.joinable()) {
      rx_thread.join();
    }
  }

  void run_client_receive() { client->receive(); }

  void send_to_server(byte_buffer pdu, const std::string& dest_addr, uint16_t port)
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
    client->handle_pdu(std::move(pdu), addr_storage);
  }

  dummy_network_gateway_control_notifier server_control_notifier;
  dummy_network_gateway_control_notifier client_control_notifier;

  dummy_network_gateway_data_notifier_with_src_addr server_data_notifier;
  dummy_network_gateway_data_notifier_with_src_addr client_data_notifier;

  std::unique_ptr<udp_network_gateway> server, client;

  inline_task_executor io_tx_executor;

  std::string server_address_v4 = "127.0.0.1";
  std::string client_address_v4 = "127.0.1.1";

  std::string server_address_v6 = "::1";
  std::string client_address_v6 = "::1";

  std::string server_hostname = "localhost";
  std::string client_hostname = "localhost";

private:
  std::thread       rx_thread;
  std::atomic<bool> stop_token = {false};
};

TEST_F(udp_network_gateway_tester, when_binding_on_bogus_address_then_bind_fails)
{
  udp_network_gateway_config config;
  config.bind_address = "1.1.1.1";
  config.bind_port    = 0;
  config.reuse_addr   = true;
  set_config(config, config);
  ASSERT_FALSE(server->create_and_bind());
}

TEST_F(udp_network_gateway_tester, when_binding_on_bogus_v6_address_then_bind_fails)
{
  udp_network_gateway_config config;
  config.bind_address = "1:1::";
  config.bind_port    = 0;
  config.reuse_addr   = true;
  set_config(config, config);
  ASSERT_FALSE(server->create_and_bind());
}

TEST_F(udp_network_gateway_tester, when_binding_on_invalid_interface_then_bind_fails)
{
  udp_network_gateway_config valid_config;
  valid_config.bind_address   = "127.0.0.1";
  valid_config.bind_port      = 0;
  valid_config.bind_interface = "lo";

  udp_network_gateway_config invalid_config = valid_config;
  invalid_config.bind_interface             = "invalid";

  set_config(valid_config, invalid_config);

  ASSERT_TRUE(server->create_and_bind());
  unique_fd server_socket{server->get_socket_fd()};

  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  ASSERT_NE(server_port.value(), 0);

  ASSERT_FALSE(client->create_and_bind());
  EXPECT_EQ(client->get_socket_fd(), -1);
  EXPECT_FALSE(client->get_bind_port().has_value());

  std::string client_address = "sentinel";
  EXPECT_FALSE(client->get_bind_address(client_address));
  EXPECT_EQ(client_address, "no address");
}

TEST_F(udp_network_gateway_tester, when_binding_with_an_empty_address_then_bind_fails)
{
  udp_network_gateway_config valid_config;
  valid_config.bind_address = "127.0.0.1";
  valid_config.bind_port    = 0;

  udp_network_gateway_config invalid_config = valid_config;
  invalid_config.bind_address               = "";

  set_config(valid_config, invalid_config);

  ASSERT_TRUE(server->create_and_bind());
  unique_fd server_socket{server->get_socket_fd()};

  EXPECT_TRUE(server->get_bind_port().has_value());

  ASSERT_FALSE(client->create_and_bind());
  EXPECT_EQ(client->get_socket_fd(), -1);
  EXPECT_FALSE(client->get_bind_port().has_value());
}

TEST_F(udp_network_gateway_tester, when_binding_to_a_port_already_in_use_then_bind_fails)
{
  udp_network_gateway_config server_config;
  server_config.bind_address = "127.0.0.1";
  server_config.bind_port    = 0;

  server = create_udp_network_gateway({server_config, server_data_notifier, io_tx_executor, io_tx_executor});
  ASSERT_NE(server, nullptr);
  ASSERT_TRUE(server->create_and_bind());
  unique_fd server_socket{server->get_socket_fd()};

  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  ASSERT_NE(server_port.value(), 0);

  udp_network_gateway_config conflicting_config = server_config;
  conflicting_config.bind_port                  = server_port.value();

  client = create_udp_network_gateway({conflicting_config, client_data_notifier, io_tx_executor, io_tx_executor});
  ASSERT_NE(client, nullptr);

  ASSERT_FALSE(client->create_and_bind());
  EXPECT_EQ(client->get_socket_fd(), -1);
  EXPECT_FALSE(client->get_bind_port().has_value());
  EXPECT_EQ(server->get_bind_port(), server_port);
}

TEST_F(udp_network_gateway_tester, when_socket_not_initialized_then_getters_report_unavailable)
{
  udp_network_gateway_config config;
  config.bind_address = "127.0.0.1";
  config.bind_port    = 0;

  set_config(config, config);

  EXPECT_FALSE(server->get_bind_port().has_value());

  std::string address = "sentinel";
  EXPECT_FALSE(server->get_bind_address(address));
  EXPECT_EQ(address, "no address");

  ASSERT_TRUE(server->create_and_bind());
  unique_fd server_socket{server->get_socket_fd()};

  EXPECT_TRUE(server->get_bind_port().has_value());

  EXPECT_TRUE(server->get_bind_address(address));
  EXPECT_EQ(address, "127.0.0.1");
}

TEST_F(udp_network_gateway_tester, when_binding_on_localhost_then_bind_succeeds)
{
  udp_network_gateway_config config;
  config.bind_address = "127.0.0.1";
  config.bind_port    = 0;
  config.reuse_addr   = true;
  set_config(config, config);
  ASSERT_TRUE(server->create_and_bind());
  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  ASSERT_EQ(server_address, "127.0.0.1");
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  ASSERT_NE(server_port.value(), 0);
}

TEST_F(udp_network_gateway_tester, when_binding_on_v6_localhost_then_bind_succeeds)
{
  udp_network_gateway_config config;
  config.bind_address = "::1";
  config.bind_port    = 0;
  config.reuse_addr   = true;
  set_config(config, config);
  ASSERT_TRUE(server->create_and_bind());
  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  ASSERT_EQ(server_address, "::1");
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  ASSERT_NE(server_port.value(), 0);
}

TEST_F(udp_network_gateway_tester, when_config_valid_then_trx_succeeds)
{
  // create server config
  udp_network_gateway_config server_config;
  server_config.bind_address      = server_address_v4;
  server_config.bind_port         = 0;
  server_config.non_blocking_mode = true;

  // create client config
  udp_network_gateway_config client_config;
  client_config.bind_address      = client_address_v4;
  client_config.bind_port         = 0;
  client_config.non_blocking_mode = true;

  // set configs
  set_config(server_config, client_config);

  // create and bind gateways
  ASSERT_TRUE(server->create_and_bind());
  ASSERT_TRUE(client->create_and_bind());
  start_receive_thread();

  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  byte_buffer pdu_small(make_small_tx_byte_buffer());
  send_to_server(pdu_small.copy(), server_address_v4, server_port.value());
  byte_buffer pdu_large(make_large_tx_byte_buffer());
  send_to_server(pdu_large.copy(), server_address_v4, server_port.value());
  byte_buffer pdu_oversized(make_oversized_tx_byte_buffer());
  send_to_server(pdu_oversized.copy(), server_address_v4, server_port.value());

  // check reception of small PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_small);
  }
  // check reception of large PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_large);
  }
  // oversized PDU not expected to be received
  ASSERT_TRUE(server_data_notifier.empty());
}

TEST_F(udp_network_gateway_tester, when_pdus_are_transmitted_and_received_then_they_are_counted)
{
  udp_network_gateway_config server_config;
  server_config.bind_address      = server_address_v4;
  server_config.bind_port         = 0;
  server_config.non_blocking_mode = true;

  udp_network_gateway_config client_config;
  client_config.bind_address      = client_address_v4;
  client_config.bind_port         = 0;
  client_config.non_blocking_mode = true;

  set_config(server_config, client_config);

  ASSERT_TRUE(server->create_and_bind());
  ASSERT_TRUE(client->create_and_bind());
  start_receive_thread();

  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  byte_buffer pdu_small(make_small_tx_byte_buffer());
  send_to_server(pdu_small.copy(), server_address_v4, server_port.value());
  byte_buffer pdu_large(make_large_tx_byte_buffer());
  send_to_server(pdu_large.copy(), server_address_v4, server_port.value());
  byte_buffer pdu_oversized(make_oversized_tx_byte_buffer());
  send_to_server(pdu_oversized.copy(), server_address_v4, server_port.value());

  ASSERT_TRUE(server_data_notifier.get_rx_pdu_blocking().has_value());
  ASSERT_TRUE(server_data_notifier.get_rx_pdu_blocking().has_value());
  // Stop receiving, so that the RX counters are no longer being updated.
  stop_receive_thread();

  const uint64_t expected_bytes = pdu_small.length() + pdu_large.length();

  // The oversized PDU is dropped by the client before being written to the socket.
  udp_network_gateway_metrics client_m = client->get_metrics();
  EXPECT_EQ(client_m.nof_tx_pdus, 2);
  EXPECT_EQ(client_m.nof_tx_bytes, expected_bytes);
  EXPECT_EQ(client_m.nof_tx_dropped_pdus, 1);
  EXPECT_EQ(client_m.nof_rx_pdus, 0);

  udp_network_gateway_metrics server_m = server->get_metrics();
  EXPECT_EQ(server_m.nof_tx_pdus, 0);
  EXPECT_EQ(server_m.nof_rx_pdus, 2);
  EXPECT_EQ(server_m.nof_rx_bytes, expected_bytes);
  EXPECT_EQ(server_m.nof_rx_dropped_pdus, 0);

  // The counters keep counting from where they were.
  send_to_server(pdu_small.copy(), server_address_v4, server_port.value());
  client_m = client->get_metrics();
  EXPECT_EQ(client_m.nof_tx_pdus, 3);
  EXPECT_EQ(client_m.nof_tx_bytes, expected_bytes + pdu_small.length());
}

TEST_F(udp_network_gateway_tester, when_v6_config_valid_then_trx_succeeds)
{
  // create server config
  udp_network_gateway_config server_config;
  server_config.bind_address      = server_address_v6;
  server_config.bind_port         = 0;
  server_config.non_blocking_mode = true;

  // create client config
  udp_network_gateway_config client_config;
  client_config.bind_address      = client_address_v6;
  client_config.bind_port         = 0;
  client_config.non_blocking_mode = true;

  set_config(server_config, client_config);

  ASSERT_TRUE(server->create_and_bind());
  ASSERT_TRUE(client->create_and_bind());
  start_receive_thread();

  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  byte_buffer pdu_small(make_small_tx_byte_buffer());
  send_to_server(pdu_small.copy(), server_address_v6, server_port.value());
  byte_buffer pdu_large(make_large_tx_byte_buffer());
  send_to_server(pdu_large.copy(), server_address_v6, server_port.value());
  byte_buffer pdu_oversized(make_oversized_tx_byte_buffer());
  send_to_server(pdu_oversized.copy(), server_address_v6, server_port.value());

  // check reception of small PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_small);
  }
  // check reception of large PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_large);
  }
  // oversized PDU not expected to be received
  ASSERT_TRUE(server_data_notifier.empty());
}

TEST_F(udp_network_gateway_tester, when_hostname_resolved_then_trx_succeeds)
{
  // create server config
  udp_network_gateway_config server_config;
  server_config.bind_address      = server_hostname;
  server_config.bind_port         = 0;
  server_config.non_blocking_mode = true;

  udp_network_gateway_config client_config;
  client_config.bind_address      = client_hostname;
  client_config.bind_port         = 0;
  client_config.non_blocking_mode = true;

  // set client and server configs
  set_config(server_config, client_config);

  ASSERT_TRUE(server->create_and_bind());
  ASSERT_TRUE(client->create_and_bind());
  start_receive_thread();

  std::string server_address = {};
  ASSERT_TRUE(server->get_bind_address(server_address));
  std::optional<uint16_t> server_port = server->get_bind_port();
  ASSERT_TRUE(server_port.has_value());
  byte_buffer pdu_small(make_small_tx_byte_buffer());
  send_to_server(pdu_small.copy(), server_address, server_port.value());
  byte_buffer pdu_large(make_large_tx_byte_buffer());
  send_to_server(pdu_large.copy(), server_address, server_port.value());
  byte_buffer pdu_oversized(make_oversized_tx_byte_buffer());
  send_to_server(pdu_oversized.copy(), server_address, server_port.value());

  // check reception of small PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_small);
  }
  // check reception of large PDU
  {
    expected<byte_buffer> rx_pdu = server_data_notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(rx_pdu.has_value());
    ASSERT_EQ(rx_pdu.value(), pdu_large);
  }
  // oversized PDU not expected to be received
  ASSERT_TRUE(server_data_notifier.empty());
}

namespace {

class udp_network_gateway_failure_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ocudulog::init();
    peer = unique_fd{::socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0)};
    ASSERT_TRUE(peer.is_open());

    sockaddr_in address{};
    address.sin_family      = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ASSERT_EQ(::bind(peer.value(), reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
    socklen_t length = sizeof(peer_address);
    ASSERT_EQ(::getsockname(peer.value(), reinterpret_cast<sockaddr*>(&peer_address), &length), 0);
    make_gateway();
  }

  void TearDown() override
  {
    if (gateway) {
      gateway->stop();
    }
    worker.run_pending_tasks();
    gateway.reset();
    ocudulog::flush();
  }

  void make_gateway()
  {
    udp_network_gateway_config config;
    config.bind_address      = "127.0.0.1";
    config.bind_port         = 0;
    config.non_blocking_mode = true;
    config.tx_qsize          = 2;
    config.tx_max_mmsg       = 1;
    gateway                  = create_udp_network_gateway({config, notifier, worker, worker});
    ASSERT_NE(gateway, nullptr);
  }

  void bind_gateway()
  {
    ASSERT_TRUE(gateway->create_and_bind());
    // An unsubscribed gateway does not own its socket's lifetime.
    bound_socket = unique_fd{gateway->get_socket_fd()};
  }

  void submit(uint8_t tag)
  {
    byte_buffer pdu;
    ASSERT_TRUE(pdu.append(tag));
    gateway->handle_pdu(std::move(pdu), peer_address);
  }

  void expect_peer_packet(uint8_t tag)
  {
    uint8_t payload[2]{};
    ASSERT_EQ(::recv(peer.value(), payload, sizeof(payload), 0), 1);
    EXPECT_EQ(payload[0], tag);
  }

  void expect_peer_empty()
  {
    uint8_t payload[2]{};
    ASSERT_EQ(::recv(peer.value(), payload, sizeof(payload), 0), -1);
    EXPECT_EQ(errno, EAGAIN);
  }

  void send_to_gateway(uint8_t tag)
  {
    auto port = gateway->get_bind_port();
    ASSERT_TRUE(port.has_value());
    sockaddr_in destination{};
    destination.sin_family      = AF_INET;
    destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    destination.sin_port        = htons(port.value());
    ASSERT_EQ(
        ::sendto(peer.value(), &tag, sizeof(tag), 0, reinterpret_cast<sockaddr*>(&destination), sizeof(destination)),
        1);
  }

  void expect_gateway_packet(uint8_t tag)
  {
    ASSERT_FALSE(notifier.empty());
    auto pdu = notifier.get_rx_pdu_blocking();
    ASSERT_TRUE(pdu.has_value());
    ASSERT_EQ(pdu.value().length(), 1);
    EXPECT_EQ(pdu.value()[0], tag);
    EXPECT_TRUE(notifier.empty());
  }

  dummy_io_broker                                   broker;
  manual_task_worker                                worker{1, false};
  dummy_network_gateway_data_notifier_with_src_addr notifier;
  std::unique_ptr<udp_network_gateway>              gateway;
  unique_fd                                         bound_socket;
  unique_fd                                         peer;
  sockaddr_storage                                  peer_address{};
};

TEST_F(udp_network_gateway_failure_test, rejected_registration_reports_failure_and_accepting_broker_delivers_packets)
{
  bind_gateway();
  broker.accept_next_fd = false;
  ASSERT_EQ(bound_socket.release(), gateway->get_socket_fd());
  EXPECT_FALSE(gateway->subscribe_to(broker));
  EXPECT_EQ(broker.nof_registered_sockets(), 0);
  EXPECT_TRUE(notifier.empty());

  gateway.reset();
  make_gateway();
  bind_gateway();
  broker.accept_next_fd = true;
  ASSERT_EQ(bound_socket.release(), gateway->get_socket_fd());
  ASSERT_TRUE(gateway->subscribe_to(broker));
  EXPECT_TRUE(broker.is_socket_registered(gateway->get_socket_fd()));
  send_to_gateway(0x21);
  broker.handle_receive(gateway->get_socket_fd());
  expect_gateway_packet(0x21);

  gateway.reset();
  EXPECT_EQ(broker.nof_registered_sockets(), 0);
}

TEST_F(udp_network_gateway_failure_test, rejected_executor_submission_drops_packet_and_later_submission_succeeds)
{
  bind_gateway();
  ASSERT_TRUE(worker.defer([]() {}));
  submit(0x31);
  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_empty();

  submit(0x32);
  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_packet(0x32);
  expect_peer_empty();
}

TEST_F(udp_network_gateway_failure_test, full_transmit_queue_drops_only_excess_packet_and_recovers_after_draining)
{
  bind_gateway();
  submit(0x41);
  submit(0x42);
  submit(0x43);
  expect_peer_empty();

  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_packet(0x41);
  expect_peer_packet(0x42);
  expect_peer_empty();

  submit(0x44);
  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_packet(0x44);
  expect_peer_empty();
}

TEST_F(udp_network_gateway_failure_test, transmission_before_binding_is_discarded_and_bound_transmission_succeeds)
{
  submit(0x51);
  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_empty();

  bind_gateway();
  submit(0x52);
  EXPECT_TRUE(worker.run_pending_tasks());
  expect_peer_packet(0x52);
  expect_peer_empty();
}

TEST_F(udp_network_gateway_failure_test, empty_nonblocking_receive_does_not_deliver_or_replay_a_packet)
{
  bind_gateway();
  gateway->receive();
  EXPECT_TRUE(notifier.empty());

  send_to_gateway(0x61);
  gateway->receive();
  expect_gateway_packet(0x61);

  gateway->receive();
  EXPECT_TRUE(notifier.empty());
  send_to_gateway(0x62);
  gateway->receive();
  expect_gateway_packet(0x62);
}

} // namespace
