// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pdsch_device_grid_writer_cuda_impl.h"
#include "pdsch_grid_output_strategy.h"

using namespace ocudu;

namespace {

/// \brief Strategy that gives PDSCH a writer keeping the grid on the device.
///
/// The writer is created with the first grid and follows the grids after it, so the device grid is
/// allocated once and reused.
class cuda_pdsch_grid_output_strategy : public pdsch_grid_output_strategy
{
public:
  cuda_pdsch_grid_output_strategy(ocudulog::basic_logger& logger_, std::chrono::microseconds gpu_wait_timeout_) :
    logger(logger_), gpu_wait_timeout(gpu_wait_timeout_)
  {
  }

  // See interface for documentation.
  void configure(const resource_grid_context& context, shared_resource_grid& grid) override
  {
    device_writer_active = false;
    if (!grid.is_valid()) {
      return;
    }

    if (device_writer == nullptr) {
      device_writer = std::make_unique<pdsch_device_grid_writer_cuda_impl>(grid.get_writer(), gpu_wait_timeout);
    } else {
      device_writer->rebind(grid.get_writer());
    }

    if (device_writer->get_device_grid_mapping() == nullptr) {
      if (!logged_host_path) {
        logger.warning("No device grid is available for PDSCH, writing the grid on the host");
        logged_host_path = true;
      }
      return;
    }

    device_writer_active = true;
    context_of_slot      = context;
  }

  // See interface for documentation.
  resource_grid_writer& get_pdsch_writer(shared_resource_grid& grid) override
  {
    if (device_writer_active) {
      return *device_writer;
    }
    return grid.get_writer();
  }

  // See interface for documentation.
  bool before_send_grid() override
  {
    if (!device_writer_active) {
      return true;
    }
    cuda::cuda_result status = device_writer->materialize_device_grid();
    device_writer_active     = false;
    if (!status.has_value()) {
      // The resource elements PDSCH wrote on the device never reached the grid of the slot.
      // Transmitting it would put a slot on the air with the shared channel missing.
      logger.warning(context_of_slot.slot.sfn(),
                     context_of_slot.slot.slot_index(),
                     "The PDSCH device grid was not read, dropping the slot: {}",
                     status.error());
      return false;
    }
    return true;
  }

private:
  ocudulog::basic_logger&                             logger;
  std::chrono::microseconds                           gpu_wait_timeout;
  std::unique_ptr<pdsch_device_grid_writer_cuda_impl> device_writer;
  resource_grid_context                               context_of_slot      = {};
  bool                                                device_writer_active = false;
  bool                                                logged_host_path     = false;
};

} // namespace

std::unique_ptr<pdsch_grid_output_strategy>
ocudu::create_cuda_pdsch_grid_output_strategy(ocudulog::basic_logger& logger, const pdsch_grid_output_config& config)
{
  return std::make_unique<cuda_pdsch_grid_output_strategy>(logger, config.gpu_wait_timeout);
}
