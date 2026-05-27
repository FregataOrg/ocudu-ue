// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed declarations.

#pragma once

#include "ocudu/adt/lsb_bit_buffer.h"
#include "ocudu/adt/span.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include <cstdint>

namespace ocudu::ldpc::packed {
using lsb_bit_buffer_view = ocudu::lsb_bit_buffer_view;

// Abstract base class for LDPC encoders.
// Defines the public interface shared by all encoder implementations
// (e.g., AVX2 packed, generic packed).
class ldpc_encoder_packed : public ocudu::ldpc_encoder, public ocudu::ldpc_encoder_buffer
{
public:
  ~ldpc_encoder_packed() override = default;

  const ldpc_encoder_packed* as_packed_encoder() const override { return this; }

  // Encode systematic + core parity bits into internal buffer for the given OCUDU configuration.
  virtual void encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg, lsb_bit_buffer_view& codeBlock) = 0;

  // Write numBits of the encoded codeblock starting at offset into dest.
  // Transparently computes extension parity nodes on-demand.
  virtual void write_codeblock(lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const = 0;

  // Number of bits in the core region (systematic + 4 core parity, after puncturing).
  virtual uint32_t getCoreRegionBits() const = 0;
};
} // namespace ocudu::ldpc::packed
