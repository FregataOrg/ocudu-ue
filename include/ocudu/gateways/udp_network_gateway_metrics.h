// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <atomic>
#include <cstdint>

namespace ocudu {

/// Opt-in packet counters whose storage outlives the gateway and its tasks.
struct udp_network_gateway_metrics {
  std::atomic<uint64_t> tx_submitted{0};
  std::atomic<uint64_t> tx_processed{0};
  std::atomic<uint64_t> tx_sent{0};
  std::atomic<uint64_t> tx_socket_dropped{0};
  std::atomic<uint64_t> tx_application_dropped{0};
  std::atomic<uint64_t> rx_received{0};
  std::atomic<uint64_t> rx_delivered{0};
  std::atomic<uint64_t> rx_application_dropped{0};
};

} // namespace ocudu
