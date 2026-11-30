// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pdsch_device_grid_writer_cuda_impl.h"
#include "ocudu/cuda/adt/cuda_error.h"
#include <atomic>
#include <cstring>
#include <cuda_runtime.h>

using namespace ocudu;

/// Number of device grids every writer of the process has allocated.
static std::atomic<unsigned> nof_device_grid_allocations{0};

unsigned pdsch_device_grid_writer_cuda_impl::get_nof_device_grid_allocations()
{
  return nof_device_grid_allocations.load(std::memory_order_relaxed);
}

pdsch_device_grid_writer_cuda_impl::pdsch_device_grid_writer_cuda_impl(resource_grid_writer&     host_writer_,
                                                                       std::chrono::microseconds gpu_wait_timeout_,
                                                                       grid_allocation_mode      allocation_mode_) :
  host_writer(&host_writer_), gpu_wait_timeout(gpu_wait_timeout_), allocation_mode(allocation_mode_)
{
  cuda::cuda_expected<cuda::cuda_event> created_event = cuda::cuda_event::create();
  if (created_event.has_value()) {
    clear_event = std::move(created_event.value());
  }
  resize(host_writer->get_nof_ports(), host_writer->get_nof_symbols(), host_writer->get_nof_subc());
}

pdsch_device_grid_writer_cuda_impl::~pdsch_device_grid_writer_cuda_impl()
{
  if (d_grid_bf16 != nullptr) {
    cudaFree(d_grid_bf16);
    d_grid_bf16 = nullptr;
  }
}

void pdsch_device_grid_writer_cuda_impl::rebind(resource_grid_writer& host_writer_)
{
  {
    std::lock_guard<std::mutex> lock(grid_mutex);
    // A kernel that did not finish within the timeout is forgotten, so that the slots after it do
    // not wait for it again.
    if (!synchronize_locked().has_value()) {
      forget_device_mappings_locked();
    }
  }
  host_writer = &host_writer_;
  resize(host_writer->get_nof_ports(), host_writer->get_nof_symbols(), host_writer->get_nof_subc());
}

bool pdsch_device_grid_writer_cuda_impl::resize(unsigned nof_ports_, unsigned nof_symbols_, unsigned nof_subc_)
{
  size_t required_bytes = static_cast<size_t>(nof_ports_) * nof_symbols_ * nof_subc_ * 2U * sizeof(uint16_t);
  if (required_bytes > device_grid_capacity) {
    if (d_grid_bf16 != nullptr) {
      {
        std::lock_guard<std::mutex> lock(grid_mutex);
        static_cast<void>(synchronize_locked());
      }
      cudaFree(d_grid_bf16);
      d_grid_bf16 = nullptr;
    }
    cudaError_t alloc_status = (allocation_mode == grid_allocation_mode::managed)
                                   ? cudaMallocManaged(&d_grid_bf16, required_bytes, cudaMemAttachGlobal)
                                   : cudaMalloc(&d_grid_bf16, required_bytes);
    if (alloc_status != cudaSuccess) {
      device_grid_capacity    = 0;
      device_grid_bytes       = 0;
      device_grid_nof_ports   = 0;
      device_grid_nof_symbols = 0;
      device_grid_nof_subc    = 0;
      return false;
    }
    device_grid_capacity = required_bytes;
    nof_device_grid_allocations.fetch_add(1, std::memory_order_relaxed);
  }

  device_grid_bytes       = required_bytes;
  device_grid_nof_ports   = nof_ports_;
  device_grid_nof_symbols = nof_symbols_;
  device_grid_nof_subc    = nof_subc_;
  host_grid_words.resize(device_grid_bytes / sizeof(uint16_t));

  std::lock_guard<std::mutex> lock(grid_mutex);
  forget_device_mappings_locked();
  return true;
}

cuda::device_grid_mapping* pdsch_device_grid_writer_cuda_impl::get_device_grid_mapping()
{
  if ((d_grid_bf16 == nullptr) || !clear_event.is_valid()) {
    return nullptr;
  }
  return this;
}

span<uint16_t> pdsch_device_grid_writer_cuda_impl::get_grid()
{
  return {static_cast<uint16_t*>(d_grid_bf16), device_grid_bytes / sizeof(uint16_t)};
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::prepare(const cuda::cuda_stream& stream)
{
  std::lock_guard<std::mutex> lock(grid_mutex);

  cudaStream_t native_stream = static_cast<cudaStream_t>(stream.native());

  if (!device_grid_cleared) {
    nof_pending_grid_ready  = 0;
    device_grid_has_mapping = false;

    cuda::cuda_result status =
        cuda::check_cuda_error(static_cast<int>(cudaMemsetAsync(d_grid_bf16, 0, device_grid_bytes, native_stream)),
                               "clearing the PDSCH device grid");
    if (!status.has_value()) {
      clear_event_recorded = false;
      return status;
    }
    status = clear_event.record(stream);
    if (!status.has_value()) {
      clear_event_recorded = false;
      return status;
    }
    clear_event_recorded = true;
    device_grid_cleared  = true;
    return {};
  }

  if (!clear_event_recorded) {
    return {};
  }

  // The kernel the caller queues must not start before the clearing of the grid has finished.
  return cuda::check_cuda_error(
      static_cast<int>(cudaStreamWaitEvent(native_stream, static_cast<cudaEvent_t>(clear_event.native()), 0)),
      "ordering the PDSCH device grid mapping after the clearing");
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::enqueued(const cuda::cuda_stream& stream)
{
  std::lock_guard<std::mutex> lock(grid_mutex);

  cuda::cuda_event* event = get_next_grid_ready_event_locked();
  if (event == nullptr) {
    return make_unexpected(std::string("No event is available to mark the PDSCH device grid mapping"));
  }

  cuda::cuda_result status = event->record(stream);
  if (!status.has_value()) {
    return status;
  }
  ++nof_pending_grid_ready;
  device_grid_has_mapping = true;
  return {};
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::cancel()
{
  std::lock_guard<std::mutex> lock(grid_mutex);
  forget_device_mappings_locked();
  return {};
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::synchronize()
{
  std::lock_guard<std::mutex> lock(grid_mutex);
  return synchronize_locked();
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::synchronize_locked() const
{
  if (clear_event_recorded && clear_event.is_valid()) {
    cuda::cuda_result status = clear_event.wait_for(gpu_wait_timeout);
    if (!status.has_value()) {
      return status;
    }
  }
  for (unsigned i = 0; i != nof_pending_grid_ready; ++i) {
    cuda::cuda_result status = grid_ready_events[i].wait_for(gpu_wait_timeout);
    if (!status.has_value()) {
      return status;
    }
  }
  return {};
}

void pdsch_device_grid_writer_cuda_impl::forget_device_mappings_locked()
{
  nof_pending_grid_ready  = 0;
  clear_event_recorded    = false;
  device_grid_cleared     = false;
  device_grid_has_mapping = false;
}

cuda::cuda_event* pdsch_device_grid_writer_cuda_impl::get_next_grid_ready_event_locked()
{
  if (nof_pending_grid_ready < grid_ready_events.size()) {
    return &grid_ready_events[nof_pending_grid_ready];
  }

  cuda::cuda_expected<cuda::cuda_event> created_event = cuda::cuda_event::create();
  if (!created_event.has_value()) {
    return nullptr;
  }
  grid_ready_events.push_back(std::move(created_event.value()));
  return &grid_ready_events.back();
}

cuda::cuda_result pdsch_device_grid_writer_cuda_impl::materialize_device_grid()
{
  {
    std::lock_guard<std::mutex> lock(grid_mutex);
    if (!device_grid_has_mapping) {
      return {};
    }
    cuda::cuda_result status = synchronize_locked();
    if (!status.has_value()) {
      // A kernel may still write the grid, so none of it is read and the kernels are forgotten.
      forget_device_mappings_locked();
      return status;
    }
  }

  if (allocation_mode == grid_allocation_mode::managed) {
    std::memcpy(host_grid_words.data(), d_grid_bf16, device_grid_bytes);
  } else {
    cuda::cuda_result status = cuda::check_cuda_error(
        static_cast<int>(cudaMemcpy(host_grid_words.data(), d_grid_bf16, device_grid_bytes, cudaMemcpyDeviceToHost)),
        "reading the PDSCH device grid");
    if (!status.has_value()) {
      return status;
    }
  }

  static_assert(sizeof(cbf16_t) == 2U * sizeof(uint16_t), "Unexpected cbf16_t layout");
  const unsigned nof_re_per_port = device_grid_nof_symbols * device_grid_nof_subc;
  for (unsigned port = 0; port != device_grid_nof_ports; ++port) {
    for (unsigned symbol = 0; symbol != device_grid_nof_symbols; ++symbol) {
      span<cbf16_t> host_symbol = host_writer->get_view(port, symbol);
      unsigned      symbol_base = (port * nof_re_per_port + symbol * device_grid_nof_subc) * 2U;
      for (unsigned subc = 0; subc != device_grid_nof_subc; ++subc) {
        unsigned word_index = symbol_base + subc * 2U;
        // A resource element the kernel left at zero keeps what the host grid holds. The
        // declaration of this method says what zero cannot tell apart.
        if ((host_grid_words[word_index] != 0U) || (host_grid_words[word_index + 1] != 0U)) {
          host_symbol[subc].real = bf16_t(host_grid_words[word_index]);
          host_symbol[subc].imag = bf16_t(host_grid_words[word_index + 1]);
        }
      }
    }
  }

  std::lock_guard<std::mutex> lock(grid_mutex);
  forget_device_mappings_locked();
  return {};
}

span<const cf_t> pdsch_device_grid_writer_cuda_impl::put(unsigned                                   port,
                                                         unsigned                                   l,
                                                         unsigned                                   k_init,
                                                         const bounded_bitset<MAX_NOF_SUBCARRIERS>& mask,
                                                         span<const cf_t>                           symbols)
{
  return host_writer->put(port, l, k_init, mask, symbols);
}

span<const cbf16_t> pdsch_device_grid_writer_cuda_impl::put(unsigned                                   port,
                                                            unsigned                                   l,
                                                            unsigned                                   k_init,
                                                            const bounded_bitset<MAX_NOF_SUBCARRIERS>& mask,
                                                            span<const cbf16_t>                        symbols)
{
  return host_writer->put(port, l, k_init, mask, symbols);
}

void pdsch_device_grid_writer_cuda_impl::put(unsigned port, unsigned l, unsigned k_init, span<const cf_t> symbols)
{
  host_writer->put(port, l, k_init, symbols);
}

void pdsch_device_grid_writer_cuda_impl::put(unsigned            port,
                                             unsigned            l,
                                             unsigned            k_init,
                                             unsigned            stride,
                                             span<const cbf16_t> symbols)
{
  host_writer->put(port, l, k_init, stride, symbols);
}

span<cbf16_t> pdsch_device_grid_writer_cuda_impl::get_view(unsigned port, unsigned l)
{
  return host_writer->get_view(port, l);
}

span<cbf16_t> pdsch_device_grid_writer_cuda_impl::get_buffer()
{
  return host_writer->get_buffer();
}
