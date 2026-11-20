// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/udp_network_gateway_metrics.h"
#include "fmt/format.h"
#include <array>
#include <linux/sock_diag.h>
#include <optional>
#include <sys/socket.h>

namespace ocudu {

/// Returns the kernel's lifetime socket-drop counter, including drops after the final received datagram.
inline std::optional<uint32_t> udp_benchmark_kernel_drops(int fd)
{
  std::array<uint32_t, SK_MEMINFO_VARS> memory{};
  socklen_t                             size = sizeof(memory);
  if (::getsockopt(fd, SOL_SOCKET, SO_MEMINFO, memory.data(), &size) != 0 ||
      size < (SK_MEMINFO_DROPS + 1) * sizeof(uint32_t)) {
    return std::nullopt;
  }
  return memory[SK_MEMINFO_DROPS];
}

inline std::optional<int> udp_benchmark_socket_buffer(int fd, int option)
{
  int       value = 0;
  socklen_t size  = sizeof(value);
  if (::getsockopt(fd, SOL_SOCKET, option, &value, &size) != 0) {
    return std::nullopt;
  }
  return value;
}

/// Formats final counters after both RX callbacks and TX tasks have stopped.
inline std::string udp_benchmark_metrics_json(const udp_network_gateway_metrics& metrics, int socket)
{
  const auto kernel    = udp_benchmark_kernel_drops(socket);
  const auto rcvbuf    = udp_benchmark_socket_buffer(socket, SO_RCVBUF);
  const auto sndbuf    = udp_benchmark_socket_buffer(socket, SO_SNDBUF);
  const auto submitted = metrics.tx_submitted.load(std::memory_order_relaxed);
  const auto processed = metrics.tx_processed.load(std::memory_order_relaxed);
  return fmt::format("{{\"tx_submitted\":{},\"tx_processed\":{},\"tx_sent\":{},\"send_queue_dropped\":{},"
                     "\"tx_socket_dropped\":{},\"tx_application_dropped\":{},\"rx_received\":{},"
                     "\"rx_delivered\":{},\"application_dropped\":{},\"kernel_socket_dropped\":{},"
                     "\"rcvbuf_bytes\":{},\"sndbuf_bytes\":{}}}",
                     submitted,
                     processed,
                     metrics.tx_sent.load(std::memory_order_relaxed),
                     submitted - processed,
                     metrics.tx_socket_dropped.load(std::memory_order_relaxed),
                     metrics.tx_application_dropped.load(std::memory_order_relaxed),
                     metrics.rx_received.load(std::memory_order_relaxed),
                     metrics.rx_delivered.load(std::memory_order_relaxed),
                     metrics.rx_application_dropped.load(std::memory_order_relaxed),
                     kernel.has_value() ? fmt::format("{}", kernel.value()) : "null",
                     rcvbuf.has_value() ? fmt::format("{}", rcvbuf.value()) : "null",
                     sndbuf.has_value() ? fmt::format("{}", sndbuf.value()) : "null");
}

} // namespace ocudu
