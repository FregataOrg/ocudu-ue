// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/support/device_grid_mapping.h"
#include "ocudu/phy/support/resource_grid_writer.h"
#include <chrono>
#include <cstdint>
#include <mutex>
#include <vector>

namespace ocudu {

/// \brief Resource grid writer that keeps a device resident copy of the grid for PDSCH.
///
/// Writes that reach this class on the host go to the writer the grid owns. A kernel writes into
/// the device copy through the mapping, and \ref materialize_device_grid() merges what the kernel
/// wrote into the host grid.
///
/// The device copy is a separate allocation, so the host grid and the device grid hold the same
/// resource elements only after a call to \ref materialize_device_grid().
class pdsch_device_grid_writer_cuda_impl : public resource_grid_writer, private cuda::device_grid_mapping
{
public:
  /// Memory the device grid comes from.
  enum class grid_allocation_mode {
    /// Device memory, which the host reads with a copy.
    device,
    /// Managed memory, which the host reads directly.
    managed
  };

  /// \brief Creates a writer over the writer of a host grid.
  ///
  /// \param[in] host_writer_      Writer the host writes go to.
  /// \param[in] gpu_wait_timeout_ Longest the writer waits for a kernel before treating it as stuck.
  /// \param[in] allocation_mode_  Memory the device grid comes from.
  pdsch_device_grid_writer_cuda_impl(resource_grid_writer&     host_writer_,
                                     std::chrono::microseconds gpu_wait_timeout_,
                                     grid_allocation_mode      allocation_mode_ = grid_allocation_mode::device);

  ~pdsch_device_grid_writer_cuda_impl() override;

  pdsch_device_grid_writer_cuda_impl(const pdsch_device_grid_writer_cuda_impl&)            = delete;
  pdsch_device_grid_writer_cuda_impl& operator=(const pdsch_device_grid_writer_cuda_impl&) = delete;

  /// \brief Points the writer at the writer of another host grid, keeping the device grid.
  ///
  /// Kernels still writing the device grid are waited for first. The device grid grows if the new
  /// grid is larger, and it is cleared before the next kernel writes it.
  ///
  /// \param[in] host_writer_ Writer the host writes go to.
  void rebind(resource_grid_writer& host_writer_);

  /// \brief Merges the resource elements a kernel wrote into the host grid.
  ///
  /// A resource element the kernel left at zero keeps the value the host grid holds, so host
  /// writes and kernel writes reach the same grid.
  ///
  /// The merge reads zero as the mark of a resource element no kernel wrote, because the device
  /// grid carries resource elements and not the ranges a kernel covered. A resource element a
  /// kernel wrote as exactly zero is therefore indistinguishable from one it skipped, and the
  /// host value stays. The grid of a slot starts cleared and PDSCH maps resource elements no
  /// other channel of the slot writes, so the host value at such a resource element is zero and
  /// the merge gives the same answer either way. Merging over the resource element ranges the
  /// mapper covered would remove the ambiguity.
  ///
  /// \return A successful result, or a description of the error.
  cuda::cuda_result materialize_device_grid();

  /// Returns the number of device grids every writer of the process has allocated.
  static unsigned get_nof_device_grid_allocations();

  // See interface for documentation.
  unsigned get_nof_ports() const override { return host_writer->get_nof_ports(); }

  // See interface for documentation.
  unsigned get_nof_subc() const override { return host_writer->get_nof_subc(); }

  // See interface for documentation.
  unsigned get_nof_symbols() const override { return host_writer->get_nof_symbols(); }

  // See interface for documentation.
  span<const cf_t> put(unsigned                                   port,
                       unsigned                                   l,
                       unsigned                                   k_init,
                       const bounded_bitset<MAX_NOF_SUBCARRIERS>& mask,
                       span<const cf_t>                           symbols) override;

  // See interface for documentation.
  span<const cbf16_t> put(unsigned                                   port,
                          unsigned                                   l,
                          unsigned                                   k_init,
                          const bounded_bitset<MAX_NOF_SUBCARRIERS>& mask,
                          span<const cbf16_t>                        symbols) override;

  // See interface for documentation.
  void put(unsigned port, unsigned l, unsigned k_init, span<const cf_t> symbols) override;

  // See interface for documentation.
  void put(unsigned port, unsigned l, unsigned k_init, unsigned stride, span<const cbf16_t> symbols) override;

  // See interface for documentation.
  span<cbf16_t> get_view(unsigned port, unsigned l) override;

  // See interface for documentation.
  span<cbf16_t> get_buffer() override;

  // See interface for documentation.
  cuda::device_grid_mapping* get_device_grid_mapping() override;

private:
  // See interface for documentation.
  span<uint16_t> get_grid() override;

  // See interface for documentation.
  bool aliases_host_grid() const override { return false; }

  // See interface for documentation.
  cuda::cuda_result prepare(const cuda::cuda_stream& stream) override;

  // See interface for documentation.
  cuda::cuda_result enqueued(const cuda::cuda_stream& stream) override;

  // See interface for documentation.
  cuda::cuda_result cancel() override;

  // See interface for documentation.
  cuda::cuda_result synchronize() override;

  /// Grows the device grid when the given dimensions need more memory than it holds.
  bool resize(unsigned nof_ports_, unsigned nof_symbols_, unsigned nof_subc_);

  /// Returns the event the next kernel records, creating it when every event is in use.
  cuda::cuda_event* get_next_grid_ready_event_locked();

  /// Forgets the kernels the device grid is waiting for, so the next one clears the grid first.
  void forget_device_mappings_locked();

  /// Waits for the kernels the device grid is waiting for.
  cuda::cuda_result synchronize_locked() const;

  resource_grid_writer*           host_writer;
  const std::chrono::microseconds gpu_wait_timeout;
  const grid_allocation_mode      allocation_mode;
  void*                           d_grid_bf16             = nullptr;
  bool                            clear_event_recorded    = false;
  bool                            device_grid_cleared     = false;
  bool                            device_grid_has_mapping = false;
  size_t                          device_grid_capacity    = 0;
  size_t                          device_grid_bytes       = 0;
  unsigned                        device_grid_nof_ports   = 0;
  unsigned                        device_grid_nof_symbols = 0;
  unsigned                        device_grid_nof_subc    = 0;
  std::vector<uint16_t>           host_grid_words;
  cuda::cuda_event                clear_event;
  /// Events the kernels record, reused across slots.
  std::vector<cuda::cuda_event> grid_ready_events;
  /// Number of leading entries of grid_ready_events a kernel of the current slot recorded.
  unsigned           nof_pending_grid_ready = 0;
  mutable std::mutex grid_mutex;
};

} // namespace ocudu
