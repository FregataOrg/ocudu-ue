// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief PDSCH resource grid output strategy.

#pragma once

#include "ocudu/ocudulog/logger.h"
#include "ocudu/phy/support/resource_grid_context.h"
#include "ocudu/phy/support/resource_grid_writer.h"
#include "ocudu/phy/support/shared_resource_grid.h"
#include <chrono>
#include <memory>

namespace ocudu {

/// Settings the PDSCH grid output strategy reads.
struct pdsch_grid_output_config {
  /// Gives PDSCH a writer that keeps the grid on the device.
  bool use_device_grid_writer = false;
  /// Longest the strategy waits for a kernel writing the grid before it treats the kernel as stuck.
  std::chrono::microseconds gpu_wait_timeout{100000};
};

/// \brief Selects the resource grid writer PDSCH uses, and finishes the grid before it is sent.
///
/// The downlink processor announces each slot grid with \ref configure(), hands PDSCH the writer
/// \ref get_pdsch_writer() returns, and calls \ref before_send_grid() once every PDU of the slot
/// has been processed.
class pdsch_grid_output_strategy
{
public:
  virtual ~pdsch_grid_output_strategy() = default;

  /// \brief Announces the grid of a new slot.
  ///
  /// \param[in] context Context of the slot.
  /// \param[in] grid    Grid the slot writes.
  virtual void configure(const resource_grid_context& context, shared_resource_grid& grid) = 0;

  /// \brief Returns the writer PDSCH writes the current slot with.
  ///
  /// \param[in] grid Grid of the current slot.
  virtual resource_grid_writer& get_pdsch_writer(shared_resource_grid& grid) = 0;

  /// \brief Finishes the grid of the current slot before it goes to the lower PHY.
  ///
  /// \return True when the grid carries what the slot was to transmit, false when it does not and
  ///         the slot is to be dropped.
  [[nodiscard]] virtual bool before_send_grid() = 0;
};

/// \brief Creates the PDSCH grid output strategy the configuration selects.
///
/// \param[in] logger Logger the strategy reports with.
/// \param[in] config Settings the strategy reads.
/// \return A PDSCH grid output strategy.
std::unique_ptr<pdsch_grid_output_strategy> create_pdsch_grid_output_strategy(ocudulog::basic_logger&         logger,
                                                                              const pdsch_grid_output_config& config);

/// \brief Creates the PDSCH grid output strategy that keeps the grid on the device.
///
/// \param[in] logger Logger the strategy reports with.
/// \param[in] config Settings the strategy reads.
/// \return A PDSCH grid output strategy, or \c nullptr when the build has no CUDA support.
std::unique_ptr<pdsch_grid_output_strategy>
create_cuda_pdsch_grid_output_strategy(ocudulog::basic_logger& logger, const pdsch_grid_output_config& config);

} // namespace ocudu
