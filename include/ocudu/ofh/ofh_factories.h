// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ofh_controller.h"
#include "ocudu/ofh/ofh_sector.h"
#include "ocudu/ofh/ofh_sector_config.h"
#include "ocudu/ofh/ofh_uplane_rx_symbol_notifier.h"
#include "ocudu/ofh/receiver/ofh_sequence_id_checker.h"
#include "ocudu/ofh/timing/ofh_timing_manager.h"
#include <memory>

namespace ocudu {
class task_executor;

namespace ofh {

/// \brief Creates a sequence identifier checker that tracks the expected sequence identifier of every eAxC of the
/// given reception eAxC list.
std::unique_ptr<sequence_id_checker> create_sequence_id_checker(span<const unsigned> eaxc_list);

/// Open Fronthaul controller config.
struct controller_config {
  /// Cyclic prefix.
  cyclic_prefix cp;
  /// Highest subcarrier spacing.
  subcarrier_spacing scs;
  /// GPS Alpha - Valid value range: [0, 1.2288e7].
  unsigned gps_Alpha;
  /// GPS Beta - Valid value range: [-32768, 32767].
  int gps_Beta;
  /// If set to true, logs late events as warnings, otherwise as info.
  bool enable_log_warnings_for_lates;
  /// Busy waiting enabled flag.
  bool enable_busy_waiting;
};

/// Creates an Open Fronthaul timing manager with the given parameters.
std::unique_ptr<timing_manager>
create_ofh_timing_manager(const controller_config& config, ocudulog::basic_logger& logger, task_executor& executor);

/// Creates an Open Fronthaul sector.
std::unique_ptr<sector> create_ofh_sector(const sector_configuration& sector_cfg, sector_dependencies&& sector_deps);

/// \brief Creates and injects the Ethernet connections of the cells sharing one DPDK port.
///
/// Cells that use DPDK and reference the same interface are grouped: the port is initialized once with one
/// transmission queue per cell, every cell receives a transmitter bound to its own queue, and the frames received on
/// the port are dispatched to the cell they belong to. The receive polling loop of the port runs on the txrx executor
/// of the first cell of the group. Cells that do not share their interface with any other cell, cells that do not use
/// DPDK and cells with Ethernet connections already provided in the dependencies keep the per-cell Ethernet
/// connections. The call has no effect when DPDK is not available or no interface is shared.
void create_shared_dpdk_ethernet_connections(const std::vector<sector_configuration>& sector_configs,
                                             std::vector<sector_dependencies>&        sector_dependencies,
                                             ocudulog::basic_logger&                  logger);

} // namespace ofh
} // namespace ocudu
