// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Polar rate dematching and decoding on the GPU, as per TS 38.212, Section 5.3.1.

#pragma once

#include "ocudu/cuda/adt/cuda_error.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_code.h"
#include "ocudu/cuda/phy/upper/channel_coding/uci_decode_result.h"
#include <cstdint>
#include <cuda_fp16.h>
#include <memory>

namespace ocudu {
namespace cuda {

/// \brief Decodes control payloads carried by the polar code of TS 38.212, Section 5.3.1.
///
/// A decoder is configured with a code and then decodes any number of codewords of that code. The
/// code carries the decoder schedule, so the tree is walked once at build time and the kernel
/// replays a flat list of operations.
///
/// The entry points take and return device memory and queue their work on a stream. They do not
/// synchronise, so a caller reads the output only after the stream has run.
class polar_decoder
{
public:
  /// \brief Creates a decoder.
  ///
  /// Device memory for the largest code is reserved here, so configuring later never allocates.
  ///
  /// \return A decoder, or a description of the error.
  static cuda_expected<polar_decoder> create();

  /// Creates an empty decoder that holds no state.
  polar_decoder();

  ~polar_decoder();

  polar_decoder(const polar_decoder&)            = delete;
  polar_decoder& operator=(const polar_decoder&) = delete;

  polar_decoder(polar_decoder&& other) noexcept;
  polar_decoder& operator=(polar_decoder&& other) noexcept;

  /// \brief Loads the code the next codewords are decoded with, ordering the copy on a stream.
  ///
  /// \param[in] config Code built by build_polar_code(). This function copies it before returning,
  ///                   so the caller may release it immediately.
  /// \param[in] stream Stream the copy is ordered on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The copy reads from storage owned by the decoder rather than from \c config, which is
  /// why the caller may release \c config at once. That storage is also what the next call
  /// overwrites, so a decoder is not reconfigured until the previous copy has completed.
  cuda_result configure(const polar_code_config& config, const cuda_stream& stream);

  /// \brief Rate dematches and decodes one codeword, without checking a checksum.
  ///
  /// \param[out] d_output Decoded bits in device memory, one bit per byte, of \c N bytes.
  /// \param[in]  d_llrs   Log-likelihood ratios in device memory, of \c E entries.
  /// \param[in]  stream   Stream the work is enqueued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark For the uplink control channel use decode_uci() instead, which also removes the
  /// filler bits and verifies the checksum.
  cuda_result decode(uint8_t* d_output, const __half* d_llrs, const cuda_stream& stream);

  /// \brief Rate dematches, decodes and checks one uplink control payload, in a single launch.
  ///
  /// Removes the filler bits the payload was padded with, verifies the checksum, and reports both
  /// the payload and whether it can be trusted.
  ///
  /// \param[out] d_result         Outcome in device memory. \c decoded reports that the decoder
  ///                              reached a verdict, and \c status reports that the checksum
  ///                              matched. The payload carries the decoded bits either way, so
  ///                              a caller reads them only when \c status is set.
  /// \param[in]  d_llrs           Log-likelihood ratios in device memory, of \c E entries.
  /// \param[in]  nof_payload_bits Payload size, excluding the filler bits and the checksum.
  /// \param[in]  nof_filler_bits  Number of filler bits the payload was padded with.
  /// \param[in]  crc_order        Checksum size, either 6 or 11 bits.
  /// \param[in]  stream           Stream the work is enqueued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The three sizes satisfy K = nof_payload_bits + nof_filler_bits + crc_order. This
  /// function checks that before launching, because a mismatch would otherwise be read as a
  /// corrupted payload rather than as a configuration error.
  cuda_result decode_uci(uci_decode_result* d_result,
                         const __half*      d_llrs,
                         int                nof_payload_bits,
                         int                nof_filler_bits,
                         int                crc_order,
                         const cuda_stream& stream);

private:
  class impl;

  /// Returns true when the decoder holds state, false when it was default constructed or
  /// moved from.
  bool is_valid() const;

  explicit polar_decoder(std::unique_ptr<impl> state_);

  std::unique_ptr<impl> state;
};

} // namespace cuda
} // namespace ocudu
