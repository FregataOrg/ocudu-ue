// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_sdr_impl.h"

using namespace ocudu;

ru_sdr_impl::ru_sdr_impl(const ru_sdr_impl_config& config, const ru_sdr_impl_dependencies& dependencies) :
  are_metrics_enabled(config.are_metrics_enabled),
  radio_metrics_collector(),
  radio_event_logger(dependencies.radio_logger),
  radio_event_dispatcher({&radio_metrics_collector, &radio_event_logger}),
  metrics_collector(radio_metrics_collector),
  radio_unit_controller(config.srate_MHz, config.start_time)
{
}

radio_unit_sector& ru_sdr_impl::get_sector(unsigned sector_id)
{
  ocudu_assert(sector_id < sectors.size(), "Invalid sector ID '{}'. Number of sectors '{}'", sector_id, sectors.size());

  return *sectors[sector_id];
}

void ru_sdr_impl::set_lower_phy_sectors(std::vector<std::unique_ptr<ru_sdr_sector_impl>> ru_sectors)
{
  sectors = std::move(ru_sectors);

  ocudu_assert(!sectors.empty(), "SDR Radio Unit received an empty list of sectors");

  radio_unit_controller.set_lower_phy_sectors([this]() -> std::vector<lower_phy*> {
    std::vector<lower_phy*> low_phy_sectors;
    low_phy_sectors.reserve(sectors.size());
    for (auto& sector : sectors) {
      low_phy_sectors.push_back(&sector->get_lower_phy());
    }
    return low_phy_sectors;
  }());

  metrics_collector.set_lower_phy_sectors([this]() -> std::vector<lower_phy_sector_metrics_collector*> {
    std::vector<lower_phy_sector_metrics_collector*> collectors;
    collectors.reserve(sectors.size());
    for (auto& sector : sectors) {
      collectors.push_back(&sector->get_metrics_collector());
    }
    return collectors;
  }());
}
