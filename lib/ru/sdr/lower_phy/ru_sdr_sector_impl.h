// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "lower_phy_sector_metrics_collector.h"
#include "ru_lower_phy_error_adapter.h"
#include "ocudu/phy/lower/lower_phy.h"
#include "ocudu/phy/lower/lower_phy_downlink_handler.h"
#include "ocudu/phy/lower/lower_phy_rx_symbol_context.h"
#include "ocudu/phy/lower/lower_phy_rx_symbol_notifier.h"
#include "ocudu/phy/lower/lower_phy_timing_notifier.h"
#include "ocudu/phy/lower/lower_phy_uplink_request_handler.h"
#include "ocudu/ru/ru_downlink_plane.h"
#include "ocudu/ru/ru_sector.h"
#include "ocudu/ru/ru_timing_notifier.h"
#include "ocudu/ru/ru_uplink_plane.h"
#include <memory>

namespace ocudu {

class lower_phy_cfo_controller;
class lower_phy_center_freq_controller;

/// SDR based Radio Unit section implementation dependencies.
struct ru_sdr_sector_impl_dependencies {
  ocudulog::basic_logger&             logger;
  ru_timing_notifier&                 timing_notifier;
  ru_uplink_plane_rx_symbol_notifier& rx_symbol_notifier;
  ru_error_notifier&                  error_notifier;
};

/// SDR Radio Unit sector implementation.
class ru_sdr_sector_impl : public radio_unit_sector
{
  /// Radio Unit to lower PHY downlink plane adapter.
  class ru_lower_phy_downlink_adapter : public ru_downlink_plane_handler
  {
    lower_phy_downlink_handler* handler;

  public:
    ru_lower_phy_downlink_adapter();
    explicit ru_lower_phy_downlink_adapter(lower_phy_downlink_handler* handler_) : handler(std::move(handler_)) {}

    // See interface for documentation.
    void handle_dl_data(const resource_grid_context& context, const shared_resource_grid& grid) override
    {
      handler->handle_resource_grid(context, grid);
    }
  };

  /// Radio Unit to lower physical layer uplink request handler implementation.
  class ru_lower_phy_uplink_request_adapter : public ru_uplink_plane_handler
  {
    lower_phy_uplink_request_handler* handler;

  public:
    ru_lower_phy_uplink_request_adapter();
    explicit ru_lower_phy_uplink_request_adapter(lower_phy_uplink_request_handler* handler_) :
      handler(std::move(handler_))
    {
    }

    // See interface for documentation.
    void handle_prach_occasion(const prach_buffer_context& context, shared_prach_buffer buffer) override
    {
      handler->request_prach_window(context, std::move(buffer));
    }

    // See interface for documentation.
    void handle_new_uplink_slot(const resource_grid_context& context, const shared_resource_grid& grid) override
    {
      handler->request_uplink_slot(context, grid);
    }
  };

  /// Implements a lower physical layer to Radio Unit timing adapter.
  class ru_lower_phy_timing_adapter : public lower_phy_timing_notifier
  {
    ru_timing_notifier& timing_handler;

  public:
    explicit ru_lower_phy_timing_adapter(ru_timing_notifier& timing_handler_) : timing_handler(timing_handler_) {}

    // See interface for documentation.
    void on_tti_boundary(const lower_phy_timing_context& context) override
    {
      timing_handler.on_tti_boundary(tti_boundary_context{.slot = context.slot, .time_point = context.time_point});
    }

    // See interface for documentation.
    void on_ul_half_slot_boundary(const lower_phy_timing_context& context) override
    {
      timing_handler.on_ul_half_slot_boundary(context.slot.without_hyper_sfn());
    }

    // See interface for documentation.
    void on_ul_full_slot_boundary(const lower_phy_timing_context& context) override
    {
      timing_handler.on_ul_full_slot_boundary(context.slot.without_hyper_sfn());
    }
  };

  /// Lower PHY to Radio Unit received symbol adapter.
  class ru_rx_symbol_adapter : public lower_phy_rx_symbol_notifier
  {
    ru_uplink_plane_rx_symbol_notifier& notifier;

  public:
    explicit ru_rx_symbol_adapter(ru_uplink_plane_rx_symbol_notifier& notifier_) : notifier(notifier_) {}

    // See interface for documentation.
    void on_rx_prach_window(const prach_buffer_context& context, shared_prach_buffer buffer) override
    {
      notifier.on_new_prach_window_data(context, std::move(buffer));
    }

    // See interface for documentation.
    void
    on_rx_symbol(const lower_phy_rx_symbol_context& context, const shared_resource_grid& grid, bool is_valid) override
    {
      notifier.on_new_uplink_symbol(
          ru_uplink_rx_symbol_context{.slot = context.slot, .sector = context.sector, .symbol_id = context.nof_symbols},
          grid,
          is_valid);
    }
  };

public:
  explicit ru_sdr_sector_impl(const ru_sdr_sector_impl_dependencies& dependencies);

  // See interface for documentation.
  ru_sector_controller* get_controller() override { return nullptr; }

  // See interface for documentation.
  ru_downlink_plane_handler& get_downlink_plane_handler() override { return dl_adapter; }

  // See interface for documentation.
  ru_uplink_plane_handler& get_uplink_plane_handler() override { return ul_adapter; }

  /// Gets the lower PHY managed by this Radio Unit sector.
  lower_phy& get_lower_phy() { return *lo_phy; }

  /// Sets the lower PHY of this sector to the given one.
  void set_lower_phy(std::unique_ptr<lower_phy> phy);

  /// Returns the metrics collector of this lower PHY sector.
  lower_phy_sector_metrics_collector& get_metrics_collector() { return metric_collector; }

  /// Returns the lower PHY timing notifier of this Radio Unit sector.
  lower_phy_timing_notifier& get_timing_notifier() { return timing_handler; }

  /// Returns the lower PHY received symbol notifier of this Radio Unit sector.
  lower_phy_rx_symbol_notifier& get_rx_symbol_notifier() { return rx_adapter; }

  /// Returns the lower PHY error notifier of this Radio Unit sector.
  lower_phy_error_notifier& get_error_notifier() { return error_adapter; }

private:
  lower_phy_sector_metrics_collector  metric_collector;
  ru_lower_phy_timing_adapter         timing_handler;
  ru_rx_symbol_adapter                rx_adapter;
  ru_lower_phy_error_adapter          error_adapter;
  std::unique_ptr<lower_phy>          lo_phy;
  ru_lower_phy_downlink_adapter       dl_adapter;
  ru_lower_phy_uplink_request_adapter ul_adapter;
};

} // namespace ocudu
