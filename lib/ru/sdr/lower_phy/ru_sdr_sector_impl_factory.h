// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ru_sdr_sector_impl.h"
#include "ocudu/phy/lower/lower_phy_factory.h"
#include <memory>

namespace ocudu {

struct lower_phy_configuration;

/// SDR Radio Unit sector dependencies.
struct ru_sdr_sector_factory_dependencies {
  ocudulog::basic_logger&             logger;
  task_executor&                      rx_task_executor;
  task_executor&                      tx_task_executor;
  task_executor&                      dl_task_executor;
  task_executor&                      ul_task_executor;
  task_executor&                      prach_async_executor;
  baseband_gateway&                   bb_gateway;
  ru_timing_notifier&                 timing_notifier;
  ru_uplink_plane_rx_symbol_notifier& rx_symbol_notifier;
  ru_error_notifier&                  error_notifier;
};

/// Helper class that creates the lower PHY sector using the given configuration.
std::unique_ptr<ru_sdr_sector_impl> create_lower_phy_sector(const lower_phy_configuration&            lower_phy_config,
                                                            const ru_sdr_sector_factory_dependencies& sector_deps);

} // namespace ocudu
