// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/cuda/adt/gpu_wait_quarantine.h"
#include "ocudu/cuda/adt/cuda_stream.h"

using namespace ocudu;
using namespace ocudu::cuda;

unsigned gpu_wait_quarantine::on_wait_timeout(const cuda_stream& stream)
{
  std::lock_guard<std::mutex> lock(mutex);

  ++nof_timeouts;
  off_gpu = true;

  // Repeated timeouts on one stream share an entry, because an event recorded again in that stream
  // sits behind every piece of work that the earlier recordings sat behind.
  const void* stream_key = stream.native();
  auto        entry      = pending.begin();
  while ((entry != pending.end()) && (entry->stream_key != stream_key)) {
    ++entry;
  }

  if (entry == pending.end()) {
    cuda_expected<cuda_event> event = cuda_event::create();
    if (!event.has_value()) {
      never_drains = true;
      return nof_timeouts;
    }
    pending.push_back({stream_key, std::move(event.value())});
    entry = std::prev(pending.end());
  }

  if (!entry->event.record(stream).has_value()) {
    never_drains = true;
  }

  return nof_timeouts;
}

gpu_wait_quarantine::state gpu_wait_quarantine::poll()
{
  std::lock_guard<std::mutex> lock(mutex);

  if (!off_gpu) {
    return state::on_gpu;
  }
  if (never_drains) {
    return state::off_gpu;
  }

  for (const pending_work& work : pending) {
    // An event of a failed context never reports completion, which keeps the component off the GPU.
    if (!work.event.is_completed()) {
      return state::off_gpu;
    }
  }

  // The events are kept for later timeouts on the same streams.
  off_gpu = false;
  return state::back_on_gpu;
}

unsigned gpu_wait_quarantine::get_nof_timeouts() const
{
  std::lock_guard<std::mutex> lock(mutex);
  return nof_timeouts;
}

bool ocudu::cuda::is_gpu_failure_count_logged(unsigned count)
{
  return (count != 0) && ((count & (count - 1)) == 0);
}
