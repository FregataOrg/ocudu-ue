// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lower_phy_factory.h"
#include "ocudu/ru/sdr/ru_sdr_lower_phy_factory.h"

using namespace ocudu;

std::unique_ptr<lower_phy_sector> ocudu::create_lower_phy_sector(const lower_phy_configuration&       lower_phy_config,
                                                                 const lower_phy_sector_dependencies& sector_deps)
{
  auto sector = std::make_unique<lower_phy_sector>(sector_deps.timing_notifier);

  lower_phy_dependencies dependencies = {.logger                 = sector_deps.logger,
                                         .bb_gateway             = sector_deps.bb_gateway,
                                         .rx_symbol_notifier     = sector_deps.rx_symbol_notifier,
                                         .timing_notifier        = sector->get_timing_notifier(),
                                         .error_notifier         = sector_deps.error_notifier,
                                         .rx_task_executor       = sector_deps.rx_task_executor,
                                         .tx_task_executor       = sector_deps.tx_task_executor,
                                         .dl_task_executor       = sector_deps.dl_task_executor,
                                         .ul_task_executor       = sector_deps.ul_task_executor,
                                         .ul_demod_task_executor = sector_deps.ul_demod_task_executor,
                                         .prach_async_executor   = sector_deps.prach_async_executor,
                                         .radio_capabilities     = sector_deps.radio_capabilities};

  // Create lower PHY factory.
  auto lphy_factory = create_ru_sdr_lower_phy_factory(lower_phy_config, dependencies.prach_async_executor);
  report_error_if_not(lphy_factory, "Failed to create lower PHY factory.");

  // Create lower PHY.
  auto phy = lphy_factory->create(lower_phy_config, dependencies);
  report_error_if_not(phy, "Unable to create lower PHY.");

  // Move PHY to the sector.
  sector->set_lower_phy(std::move(phy));

  return sector;
}
