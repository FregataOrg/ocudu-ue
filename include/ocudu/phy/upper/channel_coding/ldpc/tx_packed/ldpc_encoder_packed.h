// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed declarations.

#pragma once

#include <cstdint>

namespace ldpcrt {
class ldpc_packed_bits;
struct ldpc_encoder_parameters;

// Abstract base class for LDPC encoders.
// Defines the public interface shared by all encoder implementations
// (e.g., AVX2 packed, generic packed).
class ldpc_encoder_packed
{
public:
  virtual ~ldpc_encoder_packed() = default;

  // Initialize the encoder for the given LDPC encoder parameters (lift size, base graph, iLS)
  // and encode systematic + core parity bits into internal buffer.
  virtual void encodeCodeBlockCore(const ldpc_encoder_parameters& encParams, ldpc_packed_bits& codeBlock) = 0;

  // Write numBits of the encoded codeblock starting at offset into dest.
  // Transparently computes extension parity nodes on-demand.
  virtual void writeCodeblock(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const = 0;

  // Number of bits in the core region (systematic + 4 core parity, after puncturing).
  virtual uint32_t getCoreRegionBits() const = 0;
};
} // namespace ldpcrt
