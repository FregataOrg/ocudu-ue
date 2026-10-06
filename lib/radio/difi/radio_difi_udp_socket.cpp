// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_udp_socket.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/radio/radio_constants.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <limits>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/uio.h>
#include <unistd.h>

using namespace ocudu;

radio_difi_udp_socket::~radio_difi_udp_socket()
{
  close();
}

void radio_difi_udp_socket::close()
{
  if (fd >= 0) {
    ::close(fd);
    fd = -1;
  }
}

bool radio_difi_udp_socket::open_tx(const std::string& ip, uint16_t port)
{
  fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    logger.error("failed to create socket: {}", std::strerror(errno));
    return false;
  }

  std::memset(&dest_addr, 0, sizeof(dest_addr));
  dest_addr.sin_family = AF_INET;
  dest_addr.sin_port   = htons(port);
  if (::inet_pton(AF_INET, ip.c_str(), &dest_addr.sin_addr) != 1) {
    logger.error("invalid destination IP '{}'", ip);
    close();
    return false;
  }

  return true;
}

bool radio_difi_udp_socket::open_rx(const std::string& ip, uint16_t port, size_t rx_buffer_bytes)
{
  fd = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (fd < 0) {
    logger.error("failed to create socket: {}", std::strerror(errno));
    return false;
  }

  // Large receive buffer to absorb bursts without dropping packets. SO_RCVBUF takes an int.
  const int buf_size = static_cast<int>(std::min<size_t>(rx_buffer_bytes, std::numeric_limits<int>::max()));
  // Have the kernel stamp each datagram on arrival, so a receiver can tell how early it came in rather than when it
  // got around to reading it.
  const int timestamp_on = 1;
  if (::setsockopt(fd, SOL_SOCKET, SO_TIMESTAMPNS, &timestamp_on, sizeof(timestamp_on)) < 0) {
    logger.warning("setsockopt(SO_TIMESTAMPNS) failed: {}", std::strerror(errno));
  }

  if (::setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &buf_size, sizeof(buf_size)) < 0) {
    logger.error("failed to set SO_RCVBUF: {}", std::strerror(errno));
    close();
    return false;
  }
  int       granted_size = 0;
  socklen_t granted_len  = sizeof(granted_size);
  if (::getsockopt(fd, SOL_SOCKET, SO_RCVBUF, &granted_size, &granted_len) == 0) {
    logger.info("DIFI receive buffer: requested {} bytes, granted {} bytes", buf_size, granted_size);
  }

  // 100 ms receive timeout so recv() unblocks periodically for stop checks.
  struct timeval tv = {};
  tv.tv_sec         = 0;
  tv.tv_usec        = RX_TIMEOUT_MS * 1000;
  if (::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv)) < 0) {
    logger.error("failed to set SO_RCVTIMEO: {}", std::strerror(errno));
    close();
    return false;
  }

  struct sockaddr_in bind_addr = {};
  bind_addr.sin_family         = AF_INET;
  bind_addr.sin_port           = htons(port);
  if (::inet_pton(AF_INET, ip.c_str(), &bind_addr.sin_addr) != 1) {
    logger.error("invalid bind IP '{}'", ip);
    close();
    return false;
  }

  if (::bind(fd, reinterpret_cast<const struct sockaddr*>(&bind_addr), sizeof(bind_addr)) < 0) {
    logger.error("bind to {}:{} failed: {}", ip, port, std::strerror(errno));
    close();
    return false;
  }

  return true;
}

bool radio_difi_udp_socket::send(const uint8_t* buf, size_t len)
{
  ssize_t sent = ::sendto(fd, buf, len, 0, reinterpret_cast<const struct sockaddr*>(&dest_addr), sizeof(dest_addr));
  if (sent < 0 || static_cast<size_t>(sent) != len) {
    logger.error("sendto failed: {}", std::strerror(errno));
    return false;
  }
  return true;
}

ssize_t radio_difi_udp_socket::recv(uint8_t* buf, size_t max_len)
{
  ssize_t n = ::recvfrom(fd, buf, max_len, 0, nullptr, nullptr);
  if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      // Timeout — no data within RX_TIMEOUT_MS, caller should check stop flag.
      return 0;
    }
    logger.error("recvfrom error: {}", std::strerror(errno));
    return -1;
  }
  return n;
}

ssize_t radio_difi_udp_socket::try_recv(std::optional<std::chrono::system_clock::time_point>& arrival,
                                        uint8_t*                                              buf,
                                        size_t                                                max_len)
{
  arrival.reset();

  struct iovec iov = {};
  iov.iov_base     = buf;
  iov.iov_len      = max_len;
  // Room for the one receive timestamp the socket is set up to attach.
  alignas(struct cmsghdr) uint8_t control[CMSG_SPACE(sizeof(struct timespec))];
  struct msghdr                   msg = {};
  msg.msg_iov                         = &iov;
  msg.msg_iovlen                      = 1;
  msg.msg_control                     = control;
  msg.msg_controllen                  = sizeof(control);

  const ssize_t n = ::recvmsg(fd, &msg, MSG_DONTWAIT);
  if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      return 0;
    }
    logger.error("recvmsg error: {}", std::strerror(errno));
    return -1;
  }

  for (struct cmsghdr* cmsg = CMSG_FIRSTHDR(&msg); cmsg != nullptr; cmsg = CMSG_NXTHDR(&msg, cmsg)) {
    if ((cmsg->cmsg_level != SOL_SOCKET) || (cmsg->cmsg_type != SCM_TIMESTAMPNS)) {
      continue;
    }
    struct timespec ts = {};
    std::memcpy(&ts, CMSG_DATA(cmsg), sizeof(ts));
    arrival = std::chrono::system_clock::time_point(std::chrono::duration_cast<std::chrono::system_clock::duration>(
        std::chrono::seconds(ts.tv_sec) + std::chrono::nanoseconds(ts.tv_nsec)));
  }
  return n;
}

ssize_t radio_difi_udp_socket::try_recv(uint8_t* buf, size_t max_len)
{
  const ssize_t n = ::recvfrom(fd, buf, max_len, MSG_DONTWAIT, nullptr, nullptr);
  if (n < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
      return 0;
    }
    logger.error("recvfrom error: {}", std::strerror(errno));
    return -1;
  }
  return n;
}

bool radio_difi_udp_socket::wait_readable(std::chrono::microseconds timeout)
{
  radio_difi_udp_socket* const self = this;
  return wait_any_readable(span<radio_difi_udp_socket* const>(&self, 1), timeout);
}

bool radio_difi_udp_socket::wait_any_readable(span<radio_difi_udp_socket* const> sockets,
                                              std::chrono::microseconds          timeout)
{
  ocudu_assert(sockets.size() <= RADIO_MAX_NOF_CHANNELS,
               "Cannot wait on {} sockets, at most {}.",
               sockets.size(),
               RADIO_MAX_NOF_CHANNELS);

  static_vector<struct pollfd, RADIO_MAX_NOF_CHANNELS> pfds;
  ocudulog::basic_logger*                              error_logger = nullptr;
  for (const radio_difi_udp_socket* socket : sockets) {
    if (socket->fd < 0) {
      continue;
    }
    struct pollfd& pfd = pfds.emplace_back();
    pfd.fd             = socket->fd;
    pfd.events         = POLLIN;
    error_logger       = &socket->logger;
  }
  if (pfds.empty()) {
    return false;
  }

  // ppoll() rather than poll() so sub-millisecond budgets are honoured: at a slot of 1 ms, the
  // millisecond granularity of poll() would be the whole budget.
  const auto      secs = std::chrono::duration_cast<std::chrono::seconds>(timeout);
  struct timespec ts   = {};
  ts.tv_sec            = secs.count();
  ts.tv_nsec           = std::chrono::duration_cast<std::chrono::nanoseconds>(timeout - secs).count();

  const int ret = ::ppoll(pfds.data(), pfds.size(), &ts, nullptr);
  if (ret < 0) {
    if (errno == EINTR) {
      // Interrupted by a signal — treat as "nothing ready yet"; the caller re-checks its deadline.
      return false;
    }
    error_logger->error("ppoll error: {}", std::strerror(errno));
    return false;
  }

  return (ret > 0) &&
         std::any_of(pfds.begin(), pfds.end(), [](const struct pollfd& pfd) { return (pfd.revents & POLLIN) != 0; });
}
