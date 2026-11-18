// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/cuda/adt/cuda_error.h"
#include <cstdint>

namespace ocudu {
namespace cuda {

class cuda_stream;

/// \brief Writes into a resource grid that a kernel performs on the device.
///
/// A resource grid writer that keeps the grid on the device hands one of these out. The caller
/// queues its kernel between \ref prepare() and \ref enqueued(), and what the kernel wrote becomes
/// readable on the host once \ref synchronize() returns.
///
/// Every resource element is a pair of BF16 words holding the real part and the imaginary part, in
/// the layout \c resource_grid_reader::get_buffer() describes.
class device_grid_mapping
{
public:
  virtual ~device_grid_mapping() = default;

  /// Returns the device grid the kernel writes into.
  virtual span<uint16_t> get_grid() = 0;

  /// Returns true when the device grid and the host grid share their storage.
  virtual bool aliases_host_grid() const = 0;

  /// \brief Makes the device grid ready for a kernel queued on \c stream.
  ///
  /// \param[in] stream Stream the caller queues its kernel on.
  /// \return A successful result, or a description of the error.
  virtual cuda_result prepare(const cuda_stream& stream) = 0;

  /// \brief Records that the kernel writing the grid is queued on \c stream.
  ///
  /// \param[in] stream Stream the kernel is queued on.
  /// \return A successful result, or a description of the error.
  virtual cuda_result enqueued(const cuda_stream& stream) = 0;

  /// \brief Drops a mapping that \ref prepare() started and no kernel completed.
  ///
  /// \return A successful result, or a description of the error.
  virtual cuda_result cancel() = 0;

  /// \brief Waits for the kernels queued since \ref prepare() to complete.
  ///
  /// Returning leaves the device grid complete. It does not move what the kernels wrote into the
  /// grid of the slot, which the writer that handed out this mapping does when the slot is sent.
  ///
  /// \return A successful result, or a description of the error, which covers the kernels not
  ///         completing within the configured timeout.
  virtual cuda_result synchronize() = 0;
};

} // namespace cuda
} // namespace ocudu
