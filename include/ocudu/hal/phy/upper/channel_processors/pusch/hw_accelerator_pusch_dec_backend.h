// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Shared hardware-accelerated PUSCH decoder backend interface.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/adt/unique_function.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec.h"
#include <memory>

namespace ocudu {

class task_executor;

namespace hal {

/// Completion callback of a code block decoding request.
using hw_pusch_decoder_cb_callback = unique_function<void(const hw_pusch_decoder_outputs&)>;

/// \brief Decoding request of a single code block.
///
/// The spans must stay valid until the completion callback runs.
struct hw_pusch_decoder_cb_request {
  /// Decoding configuration, including the absolute code block identifier within the receive buffer pool.
  hw_pusch_decoder_configuration config;
  /// Rate-matched code block soft bits.
  span<const int8_t> llrs;
  /// Code block soft bits kept in the host for HARQ combining. Empty when the HARQ buffer is external.
  span<int8_t> soft_bits;
  /// Destination of the packed decoded message bits.
  span<uint8_t> message;
  /// Notifies the decoding completion.
  hw_pusch_decoder_cb_callback on_complete;
};

/// Soft bit buffer of a PUSCH decoder, allocated by the backend.
class hw_pusch_decoder_softbits_buffer
{
public:
  /// Frees the buffer.
  virtual ~hw_pusch_decoder_softbits_buffer() = default;

  /// Returns a view of the buffer.
  virtual span<int8_t> get() = 0;
};

/// \brief Hardware-accelerated PUSCH decoder backend shared by all PUSCH decoders.
///
/// The backend owns all the hardware decoding queues. It decodes individual code blocks and keeps the requests that do
/// not fit in the hardware queues pending until a queue has room.
class hw_accelerator_pusch_dec_backend
{
public:
  /// Default destructor.
  virtual ~hw_accelerator_pusch_dec_backend() = default;

  /// \brief Submits a code block for decoding.
  ///
  /// The backend calls the request completion callback from its polling executor once the code block is decoded.
  /// \param[in] request Code block decoding request.
  /// \return \c true if the backend accepted the request, \c false if the pending request list is full.
  virtual bool submit(hw_pusch_decoder_cb_request&& request) = 0;

  /// Returns \c true if the HARQ soft bits are kept in the accelerator memory.
  virtual bool is_harq_external() const = 0;

  /// Frees the HARQ context entry of a code block.
  virtual void free_harq_context_entry(unsigned absolute_cb_id) = 0;

  /// \brief Creates a soft bit buffer.
  ///
  /// The backend reads the code block soft bits of requests that point into this buffer without copying them.
  /// \param[in] nof_bytes Buffer size in bytes.
  /// \return A valid buffer on success, otherwise \c nullptr.
  virtual std::unique_ptr<hw_pusch_decoder_softbits_buffer> create_softbits_buffer(unsigned nof_bytes) = 0;
};

/// Hardware-accelerated PUSCH decoder backend factory.
class hw_accelerator_pusch_dec_backend_factory
{
public:
  /// Default destructor.
  virtual ~hw_accelerator_pusch_dec_backend_factory() = default;

  /// \brief Creates a backend.
  /// \param[in] poll_executor Executor that runs the backend hardware queue polling.
  /// \return A valid backend on success, otherwise \c nullptr.
  virtual std::shared_ptr<hw_accelerator_pusch_dec_backend> create(task_executor& poll_executor) = 0;
};

} // namespace hal
} // namespace ocudu
