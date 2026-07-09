// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

class ru_downlink_plane_handler;
class ru_uplink_plane_handler;

/// Radio Unit sector controller.
class ru_sector_controller
{
public:
  virtual ~ru_sector_controller() = default;

  /// Activates this Radio Unit sector.
  virtual void activate() = 0;

  /// Deactivates this Radio Unit sector.
  virtual void deactivate() = 0;
};

/// \brief Radio Unit sector interface.
///
/// The Radio Unit sector interface provides downlink and uplink functionality through the uplink and downlink planes,
/// allowing data transmission and reception using a radio. It also notifies timing events using the \ref
/// ru_timing_notifier.
class radio_unit_sector
{
public:
  /// Default destructor.
  virtual ~radio_unit_sector() = default;

  /// Returns the sector controller interface of this Radio Unit sector.
  virtual ru_sector_controller* get_controller() = 0;

  /// Returns the downlink plane handler interface of this Radio Unit.
  virtual ru_downlink_plane_handler& get_downlink_plane_handler() = 0;

  /// Returns the uplink plane interface handler of this Radio Unit.
  virtual ru_uplink_plane_handler& get_uplink_plane_handler() = 0;
};

} // namespace ocudu
