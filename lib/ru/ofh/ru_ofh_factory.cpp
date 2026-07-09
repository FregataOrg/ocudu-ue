// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ru/ofh/ru_ofh_factory.h"
#include "ru_ofh_impl.h"
#include "ocudu/ofh/ofh_factories.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

std::unique_ptr<radio_unit> ocudu::create_ofh_ru(const ru_ofh_configuration& config, ru_ofh_dependencies dependencies)
{
  // Prepare OFH controller configuration.
  ofh::controller_config controller_cfg;
  controller_cfg.cp                            = config.sector_configs.back().cp;
  controller_cfg.scs                           = config.sector_configs.back().scs;
  controller_cfg.gps_Alpha                     = config.gps_Alpha;
  controller_cfg.gps_Beta                      = config.gps_Beta;
  controller_cfg.enable_log_warnings_for_lates = config.sector_configs.back().enable_log_warnings_for_lates;
  controller_cfg.enable_busy_waiting           = config.enable_busy_waiting;

  // Create OFH timing controller.
  auto timing_mngr =
      ofh::create_ofh_timing_manager(controller_cfg, dependencies.logger, dependencies.rt_timing_executor);
  report_fatal_error_if_not(timing_mngr, "Unable to create OFH timing manager");

  auto ru_ofh = std::make_unique<ru_ofh_impl>(
      ru_ofh_impl_dependencies{.logger = dependencies.logger, .timing_mngr = std::move(timing_mngr)});

  std::vector<std::unique_ptr<ru_ofh_sector_impl>> sectors;
  // Create sectors.
  for (unsigned i = 0, e = config.sector_configs.size(); i != e; ++i) {
    const auto& sector_cfg  = config.sector_configs[i];
    auto&       sector_deps = dependencies.sector_dependencies[i];

    report_fatal_error_if_not(sector_cfg.max_processing_delay_slots >= 1,
                              "max_processing_delay_slots option should be greater than or equal to 1");

    report_fatal_error_if_not(
        sector_cfg.ru_operating_bw >= sector_cfg.bw,
        "The RU operating bandwidth should be greater than or equal to the bandwidth of the cell");

    auto& ru_sector = sectors.emplace_back(std::make_unique<ru_ofh_sector_impl>(
        ru_ofh_sector_impl_config{.nof_slot_offset_du_ru = config.sector_configs.back().max_processing_delay_slots,
                                  .nof_symbols_per_slot  = get_nsymb_per_slot(config.sector_configs.back().cp),
                                  .scs                   = config.sector_configs.back().scs},
        ru_ofh_sector_impl_dependencies{.error_notifier     = sector_deps.error_notifier,
                                        .rx_symbol_notifier = sector_deps.rx_symbol_notifier,
                                        .timing_notifier    = sector_deps.timing_notifier}));

    // Build OFH sector dependencies.
    ofh::sector_dependencies ofh_deps = {.logger            = sector_deps.logger,
                                         .err_notifier      = ru_sector->get_ofh_error_notifier(),
                                         .downlink_executor = sector_deps.downlink_executor,
                                         .txrx_executor     = sector_deps.txrx_executor,
                                         .uplink_executor   = sector_deps.uplink_executor,
                                         .notifier          = ru_sector->get_ofh_rx_symbol_notifier(),
                                         .eth_transmitter   = std::move(sector_deps.eth_transmitter),
                                         .eth_receiver      = std::move(sector_deps.eth_receiver)};
    // Create OFH sector.
    auto sector = ofh::create_ofh_sector(sector_cfg, std::move(ofh_deps));
    report_fatal_error_if_not(sector, "Unable to create OFH sector");
    ru_sector->set_ofh_sector(std::move(sector));

    fmt::println("Initializing the Open Fronthaul Interface for sector#{}: ul_compr=[{},{}], dl_compr=[{},{}], "
                 "prach_compr=[{},{}], prach_cp_enabled={}{}",
                 i,
                 to_string(sector_cfg.ul_compression_params.type),
                 sector_cfg.ul_compression_params.data_width,
                 to_string(sector_cfg.dl_compression_params.type),
                 sector_cfg.dl_compression_params.data_width,
                 to_string(sector_cfg.prach_compression_params.type),
                 sector_cfg.prach_compression_params.data_width,
                 sector_cfg.is_prach_control_plane_enabled,
                 (sector_cfg.bw != sector_cfg.ru_operating_bw)
                     ? fmt::format(".\nOperating a {}MHz cell over a RU with instantaneous bandwidth of {}MHz",
                                   fmt::underlying(sector_cfg.bw),
                                   fmt::underlying(sector_cfg.ru_operating_bw))
                     : fmt::format(""));
  }

  ru_ofh->set_ofh_sectors(std::move(sectors));

  return ru_ofh;
}
