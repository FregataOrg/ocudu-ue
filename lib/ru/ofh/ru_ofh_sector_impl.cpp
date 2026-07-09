// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
//

#include "ru_ofh_sector_impl.h"
#include "ocudu/ofh/receiver/ofh_receiver.h"
#include "ocudu/ofh/transmitter/ofh_transmitter.h"

using namespace ocudu;

namespace {

/// Open Fronthaul downlink handler dummy implementation.
class ru_downlink_plane_handler_dummy : public ofh::downlink_handler
{
public:
  // See interface for documentation.
  void handle_dl_data(const resource_grid_context& context, const shared_resource_grid& grid) override {}
};

/// Open Fronthaul uplink request handler dummy implementation.
class ru_uplink_plane_handler_dummy : public ofh::uplink_request_handler
{
public:
  // See interface for documentation.
  void handle_new_uplink_slot(const resource_grid_context& context, const shared_resource_grid& grid) override {}

  // See interface for documentation.
  void handle_prach_occasion(const prach_buffer_context& context, shared_prach_buffer buffer) override {}
};

} // namespace

static ru_downlink_plane_handler_dummy dummy_dl_handler;
static ru_uplink_plane_handler_dummy   dummy_ul_handler;

ru_ofh_sector_impl::ru_downlink_plane_handler_impl::ru_downlink_plane_handler_impl() : handler(&dummy_dl_handler) {}

ru_ofh_sector_impl::ru_uplink_plane_handler_impl::ru_uplink_plane_handler_impl() : handler(&dummy_ul_handler) {}

void ru_ofh_sector_impl::ota_symbol_boundary_handler::on_new_symbol(
    const ofh::slot_symbol_point_context& symbol_point_context)
{
  if (symbol_point_context.symbol_point.get_symbol_index() == half_slot_symbol) {
    notifier.on_ul_half_slot_boundary(symbol_point_context.symbol_point.get_slot());
  }

  if (symbol_point_context.symbol_point.get_symbol_index() == full_slot_symbol) {
    notifier.on_ul_full_slot_boundary(symbol_point_context.symbol_point.get_slot());
  }

  // New slots start on symbol index 0.
  if (symbol_point_context.symbol_point.get_symbol_index() == 0) {
    notifier.on_tti_boundary(tti_boundary_context{
        .slot = slot_point_extended(symbol_point_context.symbol_point.get_slot(), symbol_point_context.hfn) +
                nof_slot_offset_du_ru,
        .time_point = symbol_point_context.time_point + nof_slots_offset_du_ru_ns});
  }

  // Notify internally the new symbol.
  for (auto* notif : ofh_notifiers) {
    notif->on_new_symbol(symbol_point_context);
  }
}

ru_ofh_sector_impl::ru_ofh_sector_impl(const ru_ofh_sector_impl_config&       config,
                                       const ru_ofh_sector_impl_dependencies& dependencies) :
  error_adapter(dependencies.error_notifier),
  timing_handler(config.nof_slot_offset_du_ru, config.nof_symbols_per_slot, config.scs, dependencies.timing_notifier),
  ofh_rx_symbol_adapter(dependencies.rx_symbol_notifier)

{
}

void ru_ofh_sector_impl::set_ofh_sector(std::unique_ptr<ofh::sector> ofh_sector)
{
  ocudu_assert(ofh_sector, "Invalid OFH sector");
  sector = std::move(ofh_sector);

  // Configure the handlers.
  dl_handler = ru_downlink_plane_handler_impl(sector->get_transmitter().get_downlink_handler());
  ul_handler = ru_uplink_plane_handler_impl(sector->get_transmitter().get_uplink_request_handler());

  static_vector<ofh::ota_symbol_boundary_notifier*, 2> ofh_timing_notifiers;
  ofh_timing_notifiers.push_back(&sector->get_transmitter().get_ota_symbol_boundary_notifier());
  if (auto* notif = sector->get_receiver().get_ota_symbol_boundary_notifier()) {
    ofh_timing_notifiers.push_back(notif);
  }

  timing_handler.set_ofh_notifiers(std::move(ofh_timing_notifiers));
}
