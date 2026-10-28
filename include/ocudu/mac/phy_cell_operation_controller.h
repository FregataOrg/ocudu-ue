// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/mac/phy_cell_capabilities.h"
#include "ocudu/support/async/async_task.h"

namespace ocudu {

/// PHY cell operation controller that handles cell activation/deactivation.
class phy_cell_operation_controller
{
public:
  virtual ~phy_cell_operation_controller() = default;

  /// \brief Configures the cell and collects the capabilities of the physical layer.
  ///
  /// Runs once before the cell is activated for the first time. A cell that is not configured cannot be started.
  virtual async_task<bool> configure() = 0;

  /// \brief Returns the capabilities that the physical layer reported for the cell.
  ///
  /// Only valid once \ref configure completed successfully.
  virtual const phy_cell_capabilities& get_capabilities() const = 0;

  /// Starts the cell.
  virtual async_task<bool> start() = 0;

  /// Stops the cell.
  virtual async_task<bool> stop() = 0;
};

} // namespace ocudu
