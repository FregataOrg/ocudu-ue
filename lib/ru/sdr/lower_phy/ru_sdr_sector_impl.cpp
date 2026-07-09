// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_sdr_sector_impl.h"

using namespace ocudu;

namespace {

/// Lower PHY downlink handler dummy implementation.
class lower_phy_downlink_handler_dummy : public lower_phy_downlink_handler
{
public:
  // See interface for documentation.
  void handle_resource_grid(const resource_grid_context& context, const shared_resource_grid& grid) override {}
};

/// Lower PHY uplink request handler dummy implementation.
class lower_phy_uplink_request_handler_dummy : public lower_phy_uplink_request_handler
{
public:
  // See interface for documentation.
  void request_prach_window(const prach_buffer_context& context, shared_prach_buffer buffer) override {}

  // See interface for documentation.
  void request_uplink_slot(const resource_grid_context& context, const shared_resource_grid& grid) override {}
};

} // namespace

static lower_phy_downlink_handler_dummy       dummy_dl_handler;
static lower_phy_uplink_request_handler_dummy dummy_ul_handler;

ru_sdr_sector_impl::ru_lower_phy_downlink_adapter::ru_lower_phy_downlink_adapter() : handler(&dummy_dl_handler) {}

ru_sdr_sector_impl::ru_lower_phy_uplink_request_adapter::ru_lower_phy_uplink_request_adapter() :
  handler(&dummy_ul_handler)
{
}

ru_sdr_sector_impl::ru_sdr_sector_impl(const ru_sdr_sector_impl_dependencies& dependencies) :
  timing_handler(dependencies.timing_notifier),
  rx_adapter(dependencies.rx_symbol_notifier),
  error_adapter(dependencies.logger, dependencies.error_notifier)
{
}

void ru_sdr_sector_impl::set_lower_phy(std::unique_ptr<lower_phy> phy)
{
  ocudu_assert(phy, "Invalid lower PHY");
  lo_phy = std::move(phy);

  // Configure the downlink and uplink handlers.
  dl_adapter = ru_lower_phy_downlink_adapter(&lo_phy->get_downlink_handler());
  ul_adapter = ru_lower_phy_uplink_request_adapter(&lo_phy->get_uplink_request_handler());
}
