// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ocudulog/logger.h"
#include "ocudu/ofh/ofh_sector_config.h"

namespace ocudu {

class ru_error_notifier;
class ru_timing_notifier;
class ru_uplink_plane_rx_symbol_notifier;
class task_executor;

/// Radio Unit configuration for the Open Fronthaul implementation.
struct ru_ofh_configuration {
  /// Individual Open Fronthaul sector configurations.
  std::vector<ofh::sector_configuration> sector_configs;
  /// GPS Alpha - Valid value range: [0, 1.2288e7].
  unsigned gps_Alpha;
  /// GPS Beta - Valid value range: [-32768, 32767].
  int gps_Beta;
  /// Busy waiting enabled flag.
  bool enable_busy_waiting = false;
};

/// Radio Unit sector dependencies for the Open Fronthaul implementation.
struct ru_ofh_sector_dependencies {
  /// Radio Unit timing notifier.
  ru_timing_notifier& timing_notifier;
  /// Radio Unit error notifier.
  ru_error_notifier& error_notifier;
  /// Radio Unit received symbol notifier.
  ru_uplink_plane_rx_symbol_notifier& rx_symbol_notifier;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Downlink task executor.
  task_executor& downlink_executor;
  /// Message transmitter and receiver task executor.
  task_executor& txrx_executor;
  /// Uplink task executor.
  task_executor& uplink_executor;
  /// Optional Ethernet transmitter.
  std::optional<std::unique_ptr<ether::transmitter>> eth_transmitter;
  /// Optional Ethernet receiver.
  std::optional<std::unique_ptr<ether::receiver>> eth_receiver;
};

/// Radio Unit dependencies for the Open Fronthaul implementation.
struct ru_ofh_dependencies {
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Realtime timing task executor.
  task_executor& rt_timing_executor;
  /// Individual Open Fronthaul RU sector dependencies.
  std::vector<ru_ofh_sector_dependencies> sector_dependencies;
};

/// Returns true if the given Open Fronthaul configuration is valid, otherwise false.
bool is_valid_ru_ofh_config(const ru_ofh_configuration& config);

} // namespace ocudu
