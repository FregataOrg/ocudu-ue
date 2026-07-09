// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_ofh_factories.h"
#include "apps/services/worker_manager/worker_manager.h"
#include "apps/units/flexible_o_du/split_helpers/flexible_o_du_configs.h"
#include "ru_ofh_config_translator.h"
#include "ocudu/ru/ofh/ru_ofh_factory.h"

using namespace ocudu;

std::unique_ptr<radio_unit> ocudu::create_ofh_radio_unit(const ru_ofh_unit_config&            ru_cfg,
                                                         const flexible_o_du_ru_config&       ru_config,
                                                         const flexible_o_du_ru_dependencies& ru_dependencies)
{
  auto& ofh_exec_map = ru_dependencies.workers.get_ofh_ru_executor_mapper();

  auto&                                   logger = ocudulog::fetch_basic_logger("OFH");
  std::vector<ru_ofh_sector_dependencies> sector_dependencies;
  // Configure sector.
  for (unsigned i = 0, e = ru_cfg.cells.size(); i != e; ++i) {
    auto& sect_deps = ru_dependencies.sectors[i];
    sector_dependencies.emplace_back(
        ru_ofh_sector_dependencies{.timing_notifier    = sect_deps.timing_notifier,
                                   .error_notifier     = sect_deps.error_notifier,
                                   .rx_symbol_notifier = sect_deps.symbol_notifier,
                                   .logger             = logger,
                                   .downlink_executor  = ofh_exec_map[i].downlink_executor(),
                                   .txrx_executor      = ofh_exec_map[i].txrx_executor(),
                                   .uplink_executor    = ofh_exec_map[i].uplink_executor(),
                                   .eth_transmitter    = {},
                                   .eth_receiver       = {}});

    // Note, one executor for transmitter and receiver tasks is shared per two sectors.
  }

  return create_ofh_ru(generate_ru_ofh_config(ru_cfg, ru_config.cells, ru_config.max_processing_delay),
                       ru_ofh_dependencies{.logger              = logger,
                                           .rt_timing_executor  = ofh_exec_map.timing_executor(),
                                           .sector_dependencies = std::move(sector_dependencies)});
}
