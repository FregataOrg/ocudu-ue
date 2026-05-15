// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Packed LDPC encoder buffer — wraps a ldpcrt packed encoder for zero-copy rate matching.
#pragma once

#include "ldpc_packed_bits.h"
#include "ldpc_parameters.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include <cstdint>

namespace ocudu {

/// \brief LDPC encoder buffer wrapping a ldpcrt packed encoder.
///
/// The paired packed rate matcher accesses the encoder directly via \c get_encoder(),
/// bypassing the per-bit extraction of the generic \c write_codeblock() fallback.
class ldpc_encoder_buffer_packed : public ldpc_encoder_buffer
{
public:
  /// Associates the buffer with an ldpcrt packed encoder and codeblock length.
  void set(const ldpcrt::ldpc_encoder_packed* encoder, unsigned cb_length_bits)
  {
    encoder_       = encoder;
    codeblock_len_ = cb_length_bits;
  }

  /// Returns the encoded codeblock length in bits.
  unsigned get_codeblock_length() const override { return codeblock_len_; }

  /// Fallback: extracts unpacked bits via the encoder's packed writeCodeblock, then unpacks.
  void write_codeblock(span<uint8_t> data, unsigned offset) const override
  {
    temp_dv_.reset(data.size());
    encoder_->writeCodeblock(temp_dv_, offset, data.size());
    const uint8_t* ptr = temp_dv_.getDataPtr();
    for (unsigned i = 0, e = data.size(); i != e; ++i) {
      data[i] = (ptr[i >> 3] >> (i & 7u)) & 1u;
    }
  }

  /// Direct encoder access (fast path for paired packed rate matcher).
  const ldpcrt::ldpc_encoder_packed* get_encoder() const { return encoder_; }

  /// Sentinel tag so the packed rate matcher can verify the buffer type.
  static constexpr uint32_t PACKED_TAG = 0x504b4c44; // "PKLD"
  uint32_t                  tag() const { return PACKED_TAG; }

private:
  const ldpcrt::ldpc_encoder_packed* encoder_       = nullptr;
  unsigned                           codeblock_len_ = 0;
  mutable ldpcrt::ldpc_packed_bits   temp_dv_{ldpcrt::ldpc_parameters::MAX_ENC_CB_BUFFER_SIZE};
};

} // namespace ocudu
