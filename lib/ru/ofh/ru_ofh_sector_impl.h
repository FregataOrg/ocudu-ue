// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
//

#pragma once

#include "ocudu/ofh/ofh_error_notifier.h"
#include "ocudu/ofh/ofh_sector.h"
#include "ocudu/ofh/ofh_uplane_rx_symbol_notifier.h"
#include "ocudu/ofh/timing/ofh_ota_symbol_boundary_notifier.h"
#include "ocudu/ofh/transmitter/ofh_downlink_handler.h"
#include "ocudu/ofh/transmitter/ofh_uplink_request_handler.h"
#include "ocudu/phy/support/shared_resource_grid.h"
#include "ocudu/ru/ru_downlink_plane.h"
#include "ocudu/ru/ru_error_notifier.h"
#include "ocudu/ru/ru_sector.h"
#include "ocudu/ru/ru_timing_notifier.h"
#include "ocudu/ru/ru_uplink_plane.h"

namespace ocudu {

/// Radio Unit Open Fronthaul sector implementation configuration.
struct ru_ofh_sector_impl_config {
  unsigned           nof_slot_offset_du_ru;
  unsigned           nof_symbols_per_slot;
  subcarrier_spacing scs;
};

/// Radio Unit Open Fronthaul sector implementation dependencies.
struct ru_ofh_sector_impl_dependencies {
  ru_error_notifier&                  error_notifier;
  ru_uplink_plane_rx_symbol_notifier& rx_symbol_notifier;
  ru_timing_notifier&                 timing_notifier;
};

/// Radio Unit Open Fronthaul sector implementation.
class ru_ofh_sector_impl : public radio_unit_sector
{
  /// Radio Unit downlink plane handler implementation.
  class ru_downlink_plane_handler_impl : public ru_downlink_plane_handler
  {
    ofh::downlink_handler* handler;

  public:
    ru_downlink_plane_handler_impl();

    explicit ru_downlink_plane_handler_impl(ofh::downlink_handler& handler_) : handler(&handler_) {}

    // See interface for documentation.
    void handle_dl_data(const resource_grid_context& context, const shared_resource_grid& grid) override
    {
      handler->handle_dl_data(context, grid);
    }
  };

  /// Radio Unit uplink plane handler implementation.
  class ru_uplink_plane_handler_impl : public ru_uplink_plane_handler
  {
    ofh::uplink_request_handler* handler;

  public:
    ru_uplink_plane_handler_impl();

    explicit ru_uplink_plane_handler_impl(ofh::uplink_request_handler& handler_) : handler(&handler_) {}

    // See interface for documentation.
    void handle_prach_occasion(const prach_buffer_context& context, shared_prach_buffer buffer) override
    {
      handler->handle_prach_occasion(context, std::move(buffer));
    }

    // See interface for documentation.
    void handle_new_uplink_slot(const resource_grid_context& context, const shared_resource_grid& grid) override
    {
      handler->handle_new_uplink_slot(context, grid);
    }
  };

  /// Open Fronthaul User-Plane received symbol to Radio unit uplink plane received symbol adapter.
  class ofh_uplane_rx_symbol_adapter : public ofh::uplane_rx_symbol_notifier
  {
    ru_uplink_plane_rx_symbol_notifier& notifier;

  public:
    explicit ofh_uplane_rx_symbol_adapter(ru_uplink_plane_rx_symbol_notifier& notifier_) : notifier(notifier_) {}

    // See interface for documentation.
    void on_new_prach_window_data(const prach_buffer_context& context, shared_prach_buffer buffer) override
    {
      notifier.on_new_prach_window_data(context, std::move(buffer));
    }

    // See interface for documentation.
    void on_new_uplink_symbol(const ofh::uplane_rx_symbol_context& context,
                              shared_resource_grid                 grid,
                              bool                                 is_valid) override
    {
      notifier.on_new_uplink_symbol(
          ru_uplink_rx_symbol_context{.slot = context.slot, .sector = context.sector, .symbol_id = context.symbol},
          std::move(grid),
          is_valid);
    }
  };

  /// OTA symbol boundary handler that manages the timing notification within a sector.
  class ota_symbol_boundary_handler : public ofh::ota_symbol_boundary_notifier
  {
    const unsigned                                  nof_slot_offset_du_ru;
    const std::chrono::nanoseconds                  nof_slots_offset_du_ru_ns;
    const unsigned                                  half_slot_symbol;
    const unsigned                                  full_slot_symbol;
    ru_timing_notifier&                             notifier;
    static_vector<ota_symbol_boundary_notifier*, 2> ofh_notifiers;

  public:
    ota_symbol_boundary_handler(unsigned            nof_slot_offset_du_ru_,
                                unsigned            nof_symbols_per_slot,
                                subcarrier_spacing  scs,
                                ru_timing_notifier& notifier_) :
      nof_slot_offset_du_ru(nof_slot_offset_du_ru_),
      nof_slots_offset_du_ru_ns(nof_slot_offset_du_ru * 1000000 / slot_point(scs, 0).nof_slots_per_subframe()),
      half_slot_symbol(nof_symbols_per_slot / 2U - 1U),
      full_slot_symbol(nof_symbols_per_slot - 1U),
      notifier(notifier_)
    {
    }

    // See interface for documentation.
    void on_new_symbol(const ofh::slot_symbol_point_context& symbol_point_context) override;

    /// Set Open Fronthaul notifiers.
    void set_ofh_notifiers(static_vector<ota_symbol_boundary_notifier*, 2> notifiers)
    {
      ofh_notifiers = std::move(notifiers);
    }
  };

  /// Radio Unit error adapter for the Open Fronthaul error notifier.
  class ru_ofh_error_adapter : public ofh::error_notifier
  {
    ru_error_notifier& error_notifier;

  public:
    explicit ru_ofh_error_adapter(ru_error_notifier& notifier_) : error_notifier(notifier_) {}

    // See interface for documentation.
    void on_late_downlink_message(const ofh::error_context& context) override
    {
      error_notifier.on_late_downlink_message(ru_error_context{.slot = context.slot, .sector = context.sector});
    }

    // See interface for documentation.
    void on_late_uplink_message(const ofh::error_context& context) override
    {
      error_notifier.on_late_uplink_message(ru_error_context{.slot = context.slot, .sector = context.sector});
    }

    // See interface for documentation.
    void on_late_prach_message(const ofh::error_context& context) override
    {
      error_notifier.on_late_prach_message(ru_error_context{.slot = context.slot, .sector = context.sector});
    }
  };

public:
  ru_ofh_sector_impl(const ru_ofh_sector_impl_config& config, const ru_ofh_sector_impl_dependencies& dependencies);

  // See interface for documentation.
  ru_sector_controller* get_controller() override { return nullptr; }

  // See interface for documentation.
  ru_downlink_plane_handler& get_downlink_plane_handler() override { return dl_handler; }

  // See interface for documentation.
  ru_uplink_plane_handler& get_uplink_plane_handler() override { return ul_handler; }

  /// Returns the OTA symbol boundary notifier of this Radio Unit sector.
  ofh::ota_symbol_boundary_notifier& get_symbol_boundary_notifier() { return timing_handler; }

  /// Sets the Open Fronthaul sector of this Radio Unit sector.
  void set_ofh_sector(std::unique_ptr<ofh::sector> ofh_sector);

  /// Returns the Open Fronthaul error notifier of this Radio Unit sector.
  ofh::error_notifier& get_ofh_error_notifier() { return error_adapter; }

  /// Returns the Open Fronthaul timing notifier of this Radio Unit sector.
  ofh::ota_symbol_boundary_notifier& get_ofh_timing_notifier() { return timing_handler; }

  /// Returns the Open Fronthaul received symbol notifier of this Radio Unit sector.
  ofh::uplane_rx_symbol_notifier& get_ofh_rx_symbol_notifier() { return ofh_rx_symbol_adapter; }

  /// Returns the Open Fronthaul sector managed by this Radio Unit sector.
  ofh::sector& get_ofh_sector() { return *sector; }

private:
  ru_ofh_error_adapter           error_adapter;
  ota_symbol_boundary_handler    timing_handler;
  ofh_uplane_rx_symbol_adapter   ofh_rx_symbol_adapter;
  std::unique_ptr<ofh::sector>   sector;
  ru_downlink_plane_handler_impl dl_handler;
  ru_uplink_plane_handler_impl   ul_handler;
};

} // namespace ocudu
