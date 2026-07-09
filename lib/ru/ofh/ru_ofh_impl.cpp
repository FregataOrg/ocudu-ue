// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_ofh_impl.h"
#include "ocudu/ofh/receiver/ofh_receiver.h"

using namespace ocudu;

ru_ofh_impl::ru_ofh_impl(ru_ofh_impl_dependencies dependencies) :
  ofh_timing_mngr(std::move(dependencies.timing_mngr)),
  controller(dependencies.logger),
  metrics_collector(ofh_timing_mngr->get_metrics_collector())
{
  ocudu_assert(ofh_timing_mngr, "Invalid Open Fronthaul timing manager");
}

ru_metrics_collector* ru_ofh_impl::get_metrics_collector()
{
  return metrics_collector.disabled() ? nullptr : &metrics_collector;
}

void ru_ofh_impl::set_ofh_sectors(std::vector<std::unique_ptr<ru_ofh_sector_impl>> ofh_sectors)
{
  ocudu_assert(!ofh_sectors.empty(), "Invalid OFH sectors");

  sectors = std::move(ofh_sectors);

  controller.set_sector_controllers(
      [](ofh::operation_controller* timing_ctrl, span<std::unique_ptr<ru_ofh_sector_impl>> elems) {
        std::vector<ofh::operation_controller*> controllers;
        // Insert first the timing controller.
        controllers.push_back(timing_ctrl);

        for (const auto& elem : elems) {
          controllers.push_back(&elem->get_ofh_sector().get_operation_controller());
        }
        return controllers;
      }(&ofh_timing_mngr->get_controller(), sectors));

  metrics_collector = ru_ofh_metrics_collector_impl(
      ofh_timing_mngr->get_metrics_collector(), [](span<std::unique_ptr<ru_ofh_sector_impl>> sectors_) {
        std::vector<ofh::metrics_collector*> out;
        for (const auto& sector : sectors_) {
          if (auto* collector = sector->get_ofh_sector().get_metrics_collector()) {
            out.emplace_back(collector);
          }
        }
        return out;
      }(sectors));

  // Subscribe the OTA symbol boundary notifiers.
  std::vector<ofh::ota_symbol_boundary_notifier*> notifiers;

  // Add the sectors notifiers.
  for (auto& sector : sectors) {
    notifiers.push_back(&sector->get_ofh_timing_notifier());
  }

  ofh_timing_mngr->get_ota_symbol_boundary_notifier_manager().subscribe(notifiers);
}

ru_controller& ru_ofh_impl::get_controller()
{
  return controller;
}
