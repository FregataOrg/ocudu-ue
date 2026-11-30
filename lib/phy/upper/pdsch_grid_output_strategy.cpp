// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pdsch_grid_output_strategy.h"

using namespace ocudu;

namespace {

/// Strategy that leaves PDSCH writing the grid of the slot.
class host_pdsch_grid_output_strategy : public pdsch_grid_output_strategy
{
public:
  // See interface for documentation.
  void configure(const resource_grid_context& /* context */, shared_resource_grid& /* grid */) override {}

  // See interface for documentation.
  resource_grid_writer& get_pdsch_writer(shared_resource_grid& grid) override { return grid.get_writer(); }

  // See interface for documentation.
  bool before_send_grid() override { return true; }
};

} // namespace

std::unique_ptr<pdsch_grid_output_strategy>
ocudu::create_pdsch_grid_output_strategy(ocudulog::basic_logger& logger, const pdsch_grid_output_config& config)
{
  if (config.use_device_grid_writer) {
    std::unique_ptr<pdsch_grid_output_strategy> strategy = create_cuda_pdsch_grid_output_strategy(logger, config);
    if (strategy != nullptr) {
      return strategy;
    }
    logger.warning("The build has no CUDA support, PDSCH writes the grid on the host");
  }
  return std::make_unique<host_pdsch_grid_output_strategy>();
}
