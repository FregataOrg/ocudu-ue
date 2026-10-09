// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ethernet/dpdk/dpdk_ethernet_port_context.h"
#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace ocudu {
namespace ether {

/// \brief Registry of the DPDK Ethernet port contexts.
///
/// Initializes every unique port exactly once and hands out the same port context to all the cells that reference the
/// port, so that multiple cells can share one physical fronthaul interface. The first request for a port creates and
/// configures it with one transmission queue per cell that will be attached to it.
///
/// The registry is intended for the one-shot port initialization of the Radio Unit factory, which groups the cells by
/// interface before any port is requested: it deduplicates the initialization calls and does not track the ports
/// afterwards. The returned contexts keep the initialized ports alive on their own, so the registry itself may be
/// destroyed once every port has been requested.
class dpdk_port_registry
{
public:
  /// Returns the context of the port described by the given configuration, creating it on first use.
  ///
  /// The number of transmission queues configures how many cells can be attached to the port, as every cell owns a
  /// dedicated transmission queue.
  std::shared_ptr<dpdk_port_context> get_or_create(const dpdk_port_config& config, unsigned nof_tx_queues)
  {
    const std::lock_guard<std::mutex> lock(mutex);

    auto [it, inserted] = ports.try_emplace(config.id, nullptr);
    if (inserted) {
      it->second = dpdk_port_context::create(config, nof_tx_queues);
    }

    return it->second;
  }

private:
  std::mutex                                                mutex;
  std::map<std::string, std::shared_ptr<dpdk_port_context>> ports;
};

} // namespace ether
} // namespace ocudu
