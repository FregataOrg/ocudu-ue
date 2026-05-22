// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed declarations.

#pragma once
#include "ocudu/adt/span.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"
#include "ocudu/phy/upper/codeblock_metadata.h"
#include <cstddef>
#include <cstdint>

namespace ocudu::ldpc::packed {
class ldpc_encoder_packed;
class ldpc_packed_bits;

// Abstract base class for LDPC rate matchers.
// Defines the public interface shared by all rate matcher implementations
// (e.g., AVX2 packed, generic packed).
class ldpc_rate_matcher_packed : public ocudu::ldpc_rate_matcher
{
public:
  ~ldpc_rate_matcher_packed() override = default;

  // Perform rate matching: bit selection followed by interleaving.
  virtual void doRateMatching(const ocudu::codeblock_metadata& cfg,
                              unsigned                         output_bits,
                              const ldpc_encoder_packed&       encoder,
                              ldpc_packed_bits&                temp,
                              ldpc_packed_bits&                output) = 0;
};

} // namespace ocudu::ldpc::packed
