// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ru_ofh_controller_impl.h"
#include "ru_ofh_metrics_collector_impl.h"
#include "ru_ofh_sector_impl.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ofh/timing/ofh_timing_manager.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include "ocudu/ru/ru.h"

namespace ocudu {

/// Open Fronthaul implementation dependencies.
struct ru_ofh_impl_dependencies {
  ocudulog::basic_logger&              logger;
  std::unique_ptr<ofh::timing_manager> timing_mngr;
};

/// Open Fronthaul Radio Unit implementation.
class ru_ofh_impl : public radio_unit
{
public:
  explicit ru_ofh_impl(ru_ofh_impl_dependencies dependencies);

  // See interface for documentation.
  ru_controller& get_controller() override;

  // See interface for documentation.
  ru_metrics_collector* get_metrics_collector() override;

  // See interface for documentation.
  radio_unit_sector& get_sector(unsigned sector_id) override
  {
    ocudu_assert(
        sector_id < sectors.size(), "Invalid sector id '{}'. Number of sectors '{}'", sector_id, sectors.size());

    return *sectors[sector_id];
  }

  /// Sets the Radio Unit sectors managed by this RU.
  void set_ofh_sectors(std::vector<std::unique_ptr<ru_ofh_sector_impl>> ofh_sectors);

private:
  std::unique_ptr<ofh::timing_manager>             ofh_timing_mngr;
  std::vector<std::unique_ptr<ru_ofh_sector_impl>> sectors;
  ru_ofh_controller_impl                           controller;
  ru_ofh_metrics_collector_impl                    metrics_collector;
};

} // namespace ocudu
