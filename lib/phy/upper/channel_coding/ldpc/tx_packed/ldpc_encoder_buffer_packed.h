// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Packed LDPC encoder buffer — wraps an \c ocudu::ldpc::packed encoder for zero-copy rate matching.
#pragma once

#include "ldpc_packed_bits.h"
#include "ocudu/adt/bit_buffer.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include <cstdint>

namespace ocudu {

/// \brief LDPC encoder buffer wrapping an \c ocudu::ldpc::packed encoder.
///
/// The paired packed rate matcher accesses the encoder directly via \c get_encoder(),
/// bypassing the per-bit extraction of the generic \c write_codeblock() fallback.
class ldpc_encoder_buffer_packed : public ldpc_encoder_buffer
{
public:
  /// Associates the buffer with an \c ocudu::ldpc::packed encoder and codeblock length.
  void set(const ocudu::ldpc::packed::ldpc_encoder_packed* encoder, unsigned cb_length_bits)
  {
    encoder_       = encoder;
    codeblock_len_ = cb_length_bits;
  }

  /// Returns the encoded codeblock length in bits.
  unsigned get_codeblock_length() const override { return codeblock_len_; }

  /// Fallback: extracts unpacked bits via the encoder's packed write_codeblock, then unpacks.
  void write_codeblock(span<uint8_t> data, unsigned offset) const override
  {
    temp_dv_.reset(data.size());
    encoder_->write_codeblock(temp_dv_, offset, data.size());
    uint8_t* ptr       = temp_dv_.get_data_ptr();
    unsigned num_bytes = (data.size() + 7U) / 8U;
    ocuduvec::reverse_bits_per_byte({ptr, num_bytes});
    bit_buffer packed = bit_buffer::from_bytes({ptr, num_bytes}).first(data.size());
    ocuduvec::bit_unpack(data, packed);
  }

  /// Direct encoder access (fast path for paired packed rate matcher).
  const ocudu::ldpc::packed::ldpc_encoder_packed* get_encoder() const { return encoder_; }

  /// Sentinel tag so the packed rate matcher can verify the buffer type.
  static constexpr uint32_t PACKED_TAG = 0x504b4c44; // "PKLD"
  uint32_t                  tag() const { return PACKED_TAG; }

private:
  const ocudu::ldpc::packed::ldpc_encoder_packed* encoder_ = nullptr;
  unsigned                           codeblock_len_ = 0;
  mutable ocudu::ldpc::packed::static_ldpc_packed_bits<ocudu::ldpc::MAX_CODEBLOCK_SIZE> temp_dv_;
};

} // namespace ocudu
