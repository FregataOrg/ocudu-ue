// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_udp_socket.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "gtest/gtest.h"
#include <chrono>
#include <cstring>
#include <optional>
#include <thread>

using namespace ocudu;

/// Logger for sockets built directly by these tests.
static ocudulog::basic_logger& test_socket_logger()
{
  return ocudulog::fetch_basic_logger("difi:test", false);
}

namespace {

/// Loopback port used by these tests. Chosen to avoid clashing with DIFI defaults.
static constexpr uint16_t TEST_PORT = 19981;

TEST(RadioDifiUdpSocketTest, OpenTxAndRxSucceeds)
{
  radio_difi_udp_socket rx(test_socket_logger());
  radio_difi_udp_socket tx(test_socket_logger());

  ASSERT_TRUE(rx.open_rx("127.0.0.1", TEST_PORT));
  ASSERT_TRUE(tx.open_tx("127.0.0.1", TEST_PORT));

  EXPECT_TRUE(rx.is_open());
  EXPECT_TRUE(tx.is_open());
}

TEST(RadioDifiUdpSocketTest, CloseIsIdempotent)
{
  radio_difi_udp_socket sock(test_socket_logger());
  ASSERT_TRUE(sock.open_rx("127.0.0.1", TEST_PORT + 1));
  sock.close();
  EXPECT_FALSE(sock.is_open());
  sock.close(); // second close must not crash
  EXPECT_FALSE(sock.is_open());
}

TEST(RadioDifiUdpSocketTest, SendAndReceiveLoopback)
{
  radio_difi_udp_socket rx(test_socket_logger());
  radio_difi_udp_socket tx(test_socket_logger());

  ASSERT_TRUE(rx.open_rx("127.0.0.1", TEST_PORT + 2));
  ASSERT_TRUE(tx.open_tx("127.0.0.1", TEST_PORT + 2));

  const uint8_t tx_buf[] = {0xDE, 0xAD, 0xBE, 0xEF, 0x01, 0x02, 0x03, 0x04};
  ASSERT_TRUE(tx.send(tx_buf, sizeof(tx_buf)));

  uint8_t rx_buf[64] = {};
  ssize_t n          = rx.recv(rx_buf, sizeof(rx_buf));

  ASSERT_EQ(n, static_cast<ssize_t>(sizeof(tx_buf)));
  EXPECT_EQ(std::memcmp(rx_buf, tx_buf, sizeof(tx_buf)), 0);
}

TEST(RadioDifiUdpSocketTest, RecvReturnsZeroOnTimeout)
{
  radio_difi_udp_socket rx(test_socket_logger());
  ASSERT_TRUE(rx.open_rx("127.0.0.1", TEST_PORT + 3));

  // No sender — recv should return 0 after the 100 ms timeout.
  uint8_t buf[64] = {};
  ssize_t n       = rx.recv(buf, sizeof(buf));

  EXPECT_EQ(n, 0);
}

TEST(RadioDifiUdpSocketTest, MultiplePacketsArrivedInOrder)
{
  radio_difi_udp_socket rx(test_socket_logger());
  radio_difi_udp_socket tx(test_socket_logger());

  ASSERT_TRUE(rx.open_rx("127.0.0.1", TEST_PORT + 4));
  ASSERT_TRUE(tx.open_tx("127.0.0.1", TEST_PORT + 4));

  for (uint8_t i = 0; i < 4; ++i) {
    ASSERT_TRUE(tx.send(&i, 1));
  }

  for (uint8_t i = 0; i < 4; ++i) {
    uint8_t val = 0xFF;
    ssize_t n   = rx.recv(&val, 1);
    ASSERT_EQ(n, 1);
    EXPECT_EQ(val, i);
  }
}

// The kernel stamps each datagram on arrival, so a receiver can tell how early it came in rather than when it read it.
TEST(RadioDifiUdpSocketTest, TimestampedReceiveReportsArrival)
{
  static constexpr std::chrono::milliseconds HOLD{20};

  radio_difi_udp_socket rx(test_socket_logger());
  radio_difi_udp_socket tx(test_socket_logger());
  ASSERT_TRUE(rx.open_rx("127.0.0.1", TEST_PORT + 9));
  ASSERT_TRUE(tx.open_tx("127.0.0.1", TEST_PORT + 9));

  const uint8_t tx_buf[] = {0x01, 0x02, 0x03, 0x04};
  const auto    sent     = std::chrono::system_clock::now();
  ASSERT_TRUE(tx.send(tx_buf, sizeof(tx_buf)));

  // Read it well after it arrived: the stamp must still say when it came in.
  std::this_thread::sleep_for(HOLD);
  std::optional<std::chrono::system_clock::time_point> arrival;
  uint8_t                                              rx_buf[64] = {};
  ASSERT_EQ(rx.try_recv(arrival, rx_buf, sizeof(rx_buf)), static_cast<ssize_t>(sizeof(tx_buf)));
  ASSERT_TRUE(arrival.has_value());
  EXPECT_GE(*arrival, sent - std::chrono::milliseconds(1));
  EXPECT_LT(*arrival - sent, HOLD / 2) << "The stamp must be the arrival, not the read";

  // An empty queue reports nothing, and no stamp.
  EXPECT_EQ(rx.try_recv(arrival, rx_buf, sizeof(rx_buf)), 0);
  EXPECT_FALSE(arrival.has_value());
}

} // namespace
