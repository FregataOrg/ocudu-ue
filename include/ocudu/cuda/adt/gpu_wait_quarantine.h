// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/cuda/adt/cuda_event.h"
#include <mutex>
#include <vector>

namespace ocudu {
namespace cuda {

class cuda_stream;

/// \brief Keeps a component off the GPU while work that it gave up waiting for is still queued.
///
/// A bounded wait that gives up does not cancel the work that it waited for. That work stays queued
/// and may still read or write the buffers that it was given, so the component that gave up must
/// not queue anything that touches those buffers until the work has finished.
///
/// The quarantine records an event behind the work that a wait gave up on, and reports without
/// waiting whether every such event has completed. A quarantine may be shared by several
/// components, in which case one component that gives up takes all of them off the GPU.
///
/// A component whose event cannot be created or recorded has no way of learning when the work
/// finishes. It stays off the GPU for the lifetime of the quarantine.
class gpu_wait_quarantine
{
public:
  /// Answer of a poll.
  enum class state {
    /// No work that a wait gave up on is pending, and the component may use the GPU.
    on_gpu,
    /// Work that a wait gave up on is still pending, and the component must not use the GPU.
    off_gpu,
    /// The last pending work that a wait gave up on has just finished, and the GPU is usable again.
    back_on_gpu
  };

  gpu_wait_quarantine() = default;

  gpu_wait_quarantine(const gpu_wait_quarantine&)            = delete;
  gpu_wait_quarantine& operator=(const gpu_wait_quarantine&) = delete;

  /// \brief Takes the component off the GPU after a wait on \c stream gave up.
  ///
  /// \param[in] stream Stream that holds the work that the wait gave up on.
  /// \return Number of waits that have given up so far, this one included.
  unsigned on_wait_timeout(const cuda_stream& stream);

  /// Reports, without waiting, whether the component may use the GPU.
  state poll();

  /// Returns the number of waits that have given up so far.
  unsigned get_nof_timeouts() const;

private:
  /// Work that a wait gave up on, marked by an event recorded behind it in its stream.
  struct pending_work {
    /// Identifies the stream, and is never dereferenced.
    const void* stream_key = nullptr;
    /// Recorded behind the work that the wait gave up on.
    cuda_event event;
  };

  mutable std::mutex        mutex;
  std::vector<pending_work> pending;
  unsigned                  nof_timeouts = 0;
  bool                      off_gpu      = false;
  bool                      never_drains = false;
};

/// \brief Returns true if a failure count is worth logging.
///
/// The count is worth logging on the first failure and whenever it doubles, which reports a
/// persistent failure without writing a line per occurrence.
bool is_gpu_failure_count_logged(unsigned count);

} // namespace cuda
} // namespace ocudu
