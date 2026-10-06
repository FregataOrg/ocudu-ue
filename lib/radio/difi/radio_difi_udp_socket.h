// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <chrono>
#include <cstdint>
#include <netinet/in.h>
#include <optional>
#include <string>
#include <sys/types.h>

namespace ocudu {

/// \brief POSIX UDP socket wrapper for DIFI packet transport, not copyable or movable.
///
/// Opened either as a transmitter to a fixed remote address, or as a receiver bound to a local port.
class radio_difi_udp_socket
{
public:
  /// Default receive buffer size applied via SO_RCVBUF.
  static constexpr unsigned RX_SOCKET_BUFFER_BYTES = 2 * 1024 * 1024;
  /// Receive timeout in milliseconds, bounding how long recv() blocks with no data available.
  static constexpr unsigned RX_TIMEOUT_MS = 100;

  explicit radio_difi_udp_socket(ocudulog::basic_logger& logger_) : logger(logger_) {}
  ~radio_difi_udp_socket();
  radio_difi_udp_socket(const radio_difi_udp_socket&)            = delete;
  radio_difi_udp_socket& operator=(const radio_difi_udp_socket&) = delete;

  /// Opens a transmit socket sending to \p ip : \p port. Returns true on success.
  bool open_tx(const std::string& ip, uint16_t port);

  /// \brief Opens a receive socket bound to \p ip : \p port, "0.0.0.0" for any interface. True on success.
  ///
  /// \p rx_buffer_bytes is requested via SO_RCVBUF. The kernel caps it at net.core.rmem_max, so the size it
  /// actually granted is logged.
  bool open_rx(const std::string& ip, uint16_t port, size_t rx_buffer_bytes = RX_SOCKET_BUFFER_BYTES);

  /// Closes the socket. Safe to call if already closed.
  void close();

  bool is_open() const { return fd >= 0; }

  /// Sends \p len bytes from \p buf. Returns true if all bytes were sent.
  bool send(const uint8_t* buf, size_t len);

  /// Receives up to \p max_len bytes. Returns the byte count, 0 on timeout, or -1 on error.
  ssize_t recv(uint8_t* buf, size_t max_len);

  /// \brief Receives up to \p max_len bytes without blocking.
  ///
  /// Returns the byte count, 0 when no datagram is queued, or -1 on error. Lets a receiver drain a backlog
  /// with one system call per datagram, polling only when the queue is empty.
  ssize_t try_recv(uint8_t* buf, size_t max_len);

  /// \brief Same as try_recv(), and also reports when the kernel received the datagram.
  ///
  /// \p arrival is left empty if the kernel attached no receive timestamp.
  ssize_t try_recv(std::optional<std::chrono::system_clock::time_point>& arrival, uint8_t* buf, size_t max_len);

  /// \brief Waits for a readable datagram or \p timeout, zero polling without blocking.
  ///
  /// Lets the caller pace itself against wall-clock time rather than the fixed socket timeout.
  bool wait_readable(std::chrono::microseconds timeout);

  /// \brief Waits until any of \p sockets has a readable datagram, or \p timeout elapses.
  ///
  /// Lets one thread service several receive sockets without favouring any of them. Closed sockets are skipped.
  /// \return True if at least one socket is readable.
  static bool wait_any_readable(span<radio_difi_udp_socket* const> sockets, std::chrono::microseconds timeout);

private:
  /// Logger, owned by the stream that created this socket.
  ocudulog::basic_logger& logger;
  /// Underlying file descriptor, -1 when closed.
  int fd = -1;
  /// Destination address used by send(), populated by open_tx().
  struct sockaddr_in dest_addr = {};
};

} // namespace ocudu
