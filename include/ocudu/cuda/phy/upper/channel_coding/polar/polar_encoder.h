// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Polar encoding and rate matching on the GPU, as per TS 38.212, Section 5.3.1.

#pragma once

#include "ocudu/cuda/adt/cuda_error.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_code.h"
#include <cstdint>
#include <memory>

namespace ocudu {
namespace cuda {

/// \brief Encodes control payloads with the polar code of TS 38.212, Section 5.3.1.
///
/// An encoder is configured with a code and then encodes any number of payloads of that code.
/// Building a code derives the frozen positions and the interleaving patterns, so an encoder kept
/// across transmissions of the same shape pays for them once.
///
/// The entry points take and return device memory and queue their work on a stream. They do not
/// synchronise, so a caller reads the output only after the stream has run.
class polar_encoder
{
public:
  /// \brief Creates an encoder.
  ///
  /// Device memory for the largest code is reserved here, so configuring later never allocates.
  ///
  /// \return An encoder, or a description of the error.
  static cuda_expected<polar_encoder> create();

  /// Creates an empty encoder that holds no state.
  polar_encoder();

  ~polar_encoder();

  polar_encoder(const polar_encoder&)            = delete;
  polar_encoder& operator=(const polar_encoder&) = delete;

  polar_encoder(polar_encoder&& other) noexcept;
  polar_encoder& operator=(polar_encoder&& other) noexcept;

  /// Returns true when the encoder holds state, false when it was default constructed or moved
  /// from.
  bool is_valid() const;

  /// \brief Loads the code the next payloads are encoded with, ordering the copy on a stream.
  ///
  /// \param[in] config Code built by build_polar_code(). This function copies it before returning,
  ///                   so the caller may release it immediately.
  /// \param[in] stream Stream the copy is ordered on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The copy reads from storage owned by the encoder rather than from \c config, which is
  /// why the caller may release \c config at once. That storage is also what the next call
  /// overwrites, so an encoder is not reconfigured until the previous copy has completed.
  cuda_result configure(const polar_code_config& config, const cuda_stream& stream);

  /// \brief Encodes one payload and rate matches it, in a single launch.
  ///
  /// \param[out] d_output Rate matched codeword in device memory, one bit per byte, of \c E bytes.
  /// \param[in]  d_input  Payload in device memory, one bit per byte, already placed at the
  ///                      unfrozen positions of the codeword. The buffer holds \c N bytes, not
  ///                      \c K.
  /// \param[in]  stream   Stream the work is enqueued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The input is the placed vector rather than the payload, so the caller performs the
  /// placement. The generic polar_allocator produces exactly this layout.
  cuda_result encode_rate_match(uint8_t* d_output, const uint8_t* d_input, const cuda_stream& stream);

private:
  class impl;

  explicit polar_encoder(std::unique_ptr<impl> state_);

  std::unique_ptr<impl> state;
};

} // namespace cuda
} // namespace ocudu
