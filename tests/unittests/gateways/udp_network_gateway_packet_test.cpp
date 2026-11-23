// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/gateways/udp_network_gateway_factory.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/executors/task_worker.h"
#include "ocudu/support/io/io_broker_factory.h"
#include "ocudu/support/io/unique_fd.h"
#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <gtest/gtest.h>
#include <mutex>
#include <vector>

using namespace ocudu;
using namespace std::chrono_literals;

namespace {

constexpr size_t max_payload    = 9100;
constexpr auto   wait_budget    = 2s;
constexpr auto   rx_tail_window = 50ms;
using payload                   = std::vector<uint8_t>;

struct endpoint {
  sockaddr_storage address{};
  socklen_t        length = sizeof(address);

  uint16_t port() const
  {
    if (address.ss_family == AF_INET) {
      return ntohs(reinterpret_cast<const sockaddr_in*>(&address)->sin_port);
    }
    if (address.ss_family == AF_INET6) {
      return ntohs(reinterpret_cast<const sockaddr_in6*>(&address)->sin6_port);
    }
    return 0;
  }

  bool matches(const endpoint& other) const
  {
    if (address.ss_family != other.address.ss_family || port() != other.port()) {
      return false;
    }
    if (address.ss_family == AF_INET) {
      const auto& lhs = *reinterpret_cast<const sockaddr_in*>(&address);
      const auto& rhs = *reinterpret_cast<const sockaddr_in*>(&other.address);
      return lhs.sin_addr.s_addr == rhs.sin_addr.s_addr;
    }
    if (address.ss_family == AF_INET6) {
      const auto& lhs = *reinterpret_cast<const sockaddr_in6*>(&address);
      const auto& rhs = *reinterpret_cast<const sockaddr_in6*>(&other.address);
      return IN6_ARE_ADDR_EQUAL(&lhs.sin6_addr, &rhs.sin6_addr) && lhs.sin6_scope_id == rhs.sin6_scope_id;
    }
    return false;
  }
};

endpoint loopback(int family, uint16_t port = 0)
{
  endpoint result;
  if (family == AF_INET) {
    sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port        = htons(port);
    std::memcpy(&result.address, &addr, sizeof(addr));
    result.length = sizeof(addr);
  } else {
    sockaddr_in6 addr{};
    addr.sin6_family = AF_INET6;
    addr.sin6_addr   = in6addr_loopback;
    addr.sin6_port   = htons(port);
    std::memcpy(&result.address, &addr, sizeof(addr));
    result.length = sizeof(addr);
  }
  return result;
}

class raw_udp_peer
{
public:
  void bind_loopback(int family)
  {
    fd = unique_fd{::socket(family, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0)};
    ASSERT_TRUE(fd.is_open()) << std::strerror(errno);
    const auto bind_addr = loopback(family);
    ASSERT_EQ(::bind(fd.value(), reinterpret_cast<const sockaddr*>(&bind_addr.address), bind_addr.length), 0)
        << std::strerror(errno);
    ASSERT_EQ(::getsockname(fd.value(), reinterpret_cast<sockaddr*>(&local.address), &local.length), 0)
        << std::strerror(errno);
    ASSERT_NE(local.port(), 0);
    ASSERT_TRUE(loopback(family, local.port()).matches(local));
  }

  void send(const endpoint& dest, const payload& bytes) const
  {
    ASSERT_EQ(
        ::sendto(
            fd.value(), bytes.data(), bytes.size(), 0, reinterpret_cast<const sockaddr*>(&dest.address), dest.length),
        static_cast<ssize_t>(bytes.size()))
        << std::strerror(errno);
  }

  void expect_packet(const endpoint& expected_source, const payload& expected_bytes) const
  {
    std::array<uint8_t, max_payload> bytes;
    endpoint                         source;
    // MSG_TRUNC returns the full datagram length even if it exceeds the oracle's buffer.
    const ssize_t size = ::recvfrom(fd.value(),
                                    bytes.data(),
                                    bytes.size(),
                                    MSG_TRUNC,
                                    reinterpret_cast<sockaddr*>(&source.address),
                                    &source.length);
    ASSERT_GE(size, 0) << std::strerror(errno);
    ASSERT_EQ(static_cast<size_t>(size), expected_bytes.size());
    EXPECT_EQ(payload(bytes.begin(), bytes.begin() + size), expected_bytes);
    EXPECT_TRUE(expected_source.matches(source))
        << "source port " << source.port() << ", expected " << expected_source.port();
  }

  void expect_empty() const
  {
    uint8_t byte;
    // A zero-byte read here is an unexpected empty datagram, not an empty queue.
    ASSERT_EQ(::recv(fd.value(), &byte, sizeof(byte), MSG_TRUNC), -1) << "unexpected datagram";
    EXPECT_EQ(errno, EAGAIN);
  }

  endpoint local;

private:
  unique_fd fd;
};

payload numbered_payload(size_t size, uint16_t number, uint8_t stream)
{
  payload  bytes(size);
  uint32_t state = (static_cast<uint32_t>(number) << 8) | stream | 0x1000000;
  for (auto& byte : bytes) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    byte = static_cast<uint8_t>(state);
  }
  bytes[0] = static_cast<uint8_t>(number);
  bytes[1] = static_cast<uint8_t>(number >> 8);
  bytes[2] = stream;
  return bytes;
}

std::array<payload, 3> boundary_payloads()
{
  return {payload{}, payload{0x00, 0xff, 0x86, 0x00, 0x34, 0x01}, numbered_payload(max_payload, 0x1234, 0x56)};
}

class udp_network_gateway_packet_test : public ::testing::TestWithParam<int>,
                                        public network_gateway_data_notifier_with_src_addr
{
protected:
  void SetUp() override { ocudulog::init(); }

  void TearDown() override { destroy_gateway(); }

  void start_gateway(unsigned depth)
  {
    udp_network_gateway_config config;
    config.bind_address      = GetParam() == AF_INET ? "127.0.0.1" : "::1";
    config.bind_port         = 0;
    config.non_blocking_mode = true;
    config.rx_max_mmsg       = depth;
    config.tx_max_mmsg       = depth;
    config.tx_qsize          = 128;

    broker = create_io_broker(io_broker_type::epoll);
    ASSERT_NE(broker, nullptr);
    gateway = create_udp_network_gateway({config, *this, tx_executor, rx_executor});
    ASSERT_NE(gateway, nullptr);
    ASSERT_TRUE(gateway->create_and_bind());
    // The broker owns the socket after subscription, including in TX-only tests.
    ASSERT_TRUE(gateway->subscribe_to(*broker));
    const auto port = gateway->get_bind_port();
    ASSERT_TRUE(port.has_value());
    ASSERT_NE(*port, 0);
    gateway_addr = loopback(GetParam(), *port);
  }

  void destroy_gateway()
  {
    if (gateway != nullptr) {
      gateway->stop();
      // Stop fences TX; destruction unregisters RX while the broker and executor are still alive.
      gateway.reset();
    }
    broker.reset();
  }

  void on_new_pdu(byte_buffer pdu, const sockaddr_storage& source) override
  {
    std::lock_guard lock(rx_mutex);
    observations.push_back({{source}, {pdu.begin(), pdu.end()}, rx_executor.can_run_task_inline()});
    rx_changed.notify_one();
  }

  bool wait_for_rx_count(size_t count)
  {
    std::unique_lock lock(rx_mutex);
    return rx_changed.wait_for(lock, wait_budget, [&]() { return observations.size() >= count; });
  }

  void finish_rx(size_t count)
  {
    {
      // Keep RX admitted after the last expected delivery so a trailing duplicate is observable.
      std::unique_lock lock(rx_mutex);
      rx_changed.wait_for(lock, rx_tail_window, [&]() { return observations.size() > count; });
    }
    destroy_gateway();
    ASSERT_EQ(observations.size(), count);
  }

  void enqueue(const endpoint& dest, const payload& bytes, bool require_segments = false)
  {
    byte_buffer pdu;
    ASSERT_TRUE(pdu.append(span<const uint8_t>(bytes)));
    if (require_segments) {
      const auto segments = pdu.segments();
      auto       segment  = segments.begin();
      ASSERT_NE(segment, segments.end());
      ASSERT_NE(++segment, segments.end()) << "TX control must cross a byte-buffer segment boundary";
    }
    gateway->handle_pdu(std::move(pdu), dest.address);
  }

  void drain_tx(size_t packet_count)
  {
    ASSERT_TRUE(tx_executor.has_pending_tasks());
    for (size_t turn = 0; turn != packet_count && tx_executor.has_pending_tasks(); ++turn) {
      ASSERT_TRUE(tx_executor.try_run_next());
    }
    ASSERT_FALSE(tx_executor.has_pending_tasks());
  }

  struct observation {
    endpoint source;
    payload  bytes;
    bool     on_rx_executor;
  };

  // Wait predicates hold rx_mutex; packet assertions run only after destruction fences RX.
  std::vector<observation>             observations;
  endpoint                             gateway_addr;
  manual_task_worker                   tx_executor{128, false, true};
  std::mutex                           rx_mutex;
  std::condition_variable              rx_changed;
  task_worker                          rx_worker{"udp_packet_rx", 128};
  task_worker_executor                 rx_executor{rx_worker};
  std::unique_ptr<io_broker>           broker;
  std::unique_ptr<udp_network_gateway> gateway;
};

TEST_P(udp_network_gateway_packet_test, p1_rx_preserves_payload_and_source)
{
  raw_udp_peer peer;
  ASSERT_NO_FATAL_FAILURE(peer.bind_loopback(GetParam()));
  ASSERT_NO_FATAL_FAILURE(start_gateway(4));
  const auto expected = boundary_payloads();
  for (size_t i = 0; i != expected.size(); ++i) {
    SCOPED_TRACE(i);
    ASSERT_NO_FATAL_FAILURE(peer.send(gateway_addr, expected[i]));
    ASSERT_TRUE(wait_for_rx_count(i + 1)) << "missing RX delivery";
  }
  ASSERT_NO_FATAL_FAILURE(finish_rx(expected.size()));
  for (size_t i = 0; i != expected.size(); ++i) {
    SCOPED_TRACE(i);
    EXPECT_TRUE(observations[i].on_rx_executor);
    EXPECT_TRUE(peer.local.matches(observations[i].source));
    EXPECT_EQ(observations[i].bytes, expected[i]);
  }
}

TEST_P(udp_network_gateway_packet_test, p2_tx_preserves_payload_and_destination)
{
  std::array<raw_udp_peer, 2> peers;
  for (auto& peer : peers) {
    ASSERT_NO_FATAL_FAILURE(peer.bind_loopback(GetParam()));
  }
  ASSERT_NO_FATAL_FAILURE(start_gateway(4));
  const auto expected = boundary_payloads();
  for (size_t i = 0; i != expected.size(); ++i) {
    SCOPED_TRACE(i);
    auto& peer = peers[i % peers.size()];
    ASSERT_NO_FATAL_FAILURE(enqueue(peer.local, expected[i], expected[i].size() == max_payload));
    ASSERT_NO_FATAL_FAILURE(drain_tx(1));
    ASSERT_NO_FATAL_FAILURE(peer.expect_packet(gateway_addr, expected[i]));
  }
  destroy_gateway();
  for (const auto& peer : peers) {
    ASSERT_NO_FATAL_FAILURE(peer.expect_empty());
  }
}

TEST_P(udp_network_gateway_packet_test, p3_rx_preserves_each_sources_order_across_depths)
{
  std::array<raw_udp_peer, 2> peers;
  for (auto& peer : peers) {
    ASSERT_NO_FATAL_FAILURE(peer.bind_loopback(GetParam()));
  }
  ASSERT_NE(peers[0].local.port(), peers[1].local.port());
  for (unsigned depth : {2, 5, 16}) {
    SCOPED_TRACE(depth);
    observations.clear();
    ASSERT_NO_FATAL_FAILURE(start_gateway(depth));
    const unsigned                      per_source_burst = 3 * depth + 1;
    const unsigned                      per_source_total = 8 * per_source_burst;
    std::array<std::vector<payload>, 2> expected;
    for (unsigned first = 0; first != per_source_total; first += per_source_burst) {
      SCOPED_TRACE(first);
      for (unsigned id = first; id != first + per_source_burst; ++id) {
        for (unsigned source = 0; source != peers.size(); ++source) {
          expected[source].push_back(numbered_payload(32 + id % 47, id, source));
          ASSERT_NO_FATAL_FAILURE(peers[source].send(gateway_addr, expected[source].back()));
        }
      }
      ASSERT_TRUE(wait_for_rx_count((first + per_source_burst) * peers.size())) << "missing RX burst deliveries";
    }
    ASSERT_NO_FATAL_FAILURE(finish_rx(per_source_total * peers.size()));
    std::array<size_t, 2> next{};
    for (const auto& packet : observations) {
      EXPECT_TRUE(packet.on_rx_executor);
      const unsigned source = peers[0].local.matches(packet.source) ? 0 : 1;
      ASSERT_TRUE(peers[source].local.matches(packet.source)) << "unexpected source port " << packet.source.port();
      const size_t index = next[source]++;
      SCOPED_TRACE(::testing::Message() << "source " << source << " sequence index " << index);
      ASSERT_LT(index, expected[source].size()) << "extra datagram from source";
      EXPECT_EQ(packet.bytes, expected[source][index]);
    }
    for (unsigned source = 0; source != peers.size(); ++source) {
      EXPECT_EQ(next[source], per_source_total) << "source " << source;
    }
  }
}

TEST_P(udp_network_gateway_packet_test, p3_tx_preserves_single_producer_order_across_depths)
{
  raw_udp_peer peer;
  ASSERT_NO_FATAL_FAILURE(peer.bind_loopback(GetParam()));
  for (unsigned depth : {2, 5, 16}) {
    SCOPED_TRACE(depth);
    ASSERT_NO_FATAL_FAILURE(start_gateway(depth));
    const unsigned burst_size = 3 * depth + 1;
    for (unsigned burst = 0; burst != 8; ++burst) {
      SCOPED_TRACE(burst);
      std::vector<payload> expected;
      for (unsigned offset = 0; offset != burst_size; ++offset) {
        const unsigned id = burst * burst_size + offset;
        expected.push_back(numbered_payload(id % 8 == 0 ? max_payload : 32 + id % 47, id, 0x54));
        ASSERT_NO_FATAL_FAILURE(enqueue(peer.local, expected.back()));
      }
      ASSERT_NO_FATAL_FAILURE(drain_tx(burst_size));
      for (unsigned offset = 0; offset != burst_size; ++offset) {
        SCOPED_TRACE(offset);
        ASSERT_NO_FATAL_FAILURE(peer.expect_packet(gateway_addr, expected[offset]));
      }
      ASSERT_NO_FATAL_FAILURE(peer.expect_empty());
    }
    destroy_gateway();
    ASSERT_NO_FATAL_FAILURE(peer.expect_empty());
  }
}

INSTANTIATE_TEST_SUITE_P(loopback,
                         udp_network_gateway_packet_test,
                         ::testing::Values(AF_INET, AF_INET6),
                         [](const ::testing::TestParamInfo<int>& param) {
                           return param.param == AF_INET ? "ipv4" : "ipv6";
                         });

} // namespace
