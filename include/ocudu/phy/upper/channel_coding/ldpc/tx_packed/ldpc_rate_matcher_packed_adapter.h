// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Adapter classes exposing ldpcrt packed rate matchers through the OCUDU ldpc_rate_matcher interface.
#pragma once

#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"
#include <memory>

namespace ocudu {

/// Packed LDPC rate matcher adapter (generic / non-SIMD variant).
class ldpc_rate_matcher_packed_generic_adapter : public ldpc_rate_matcher
{
public:
  ldpc_rate_matcher_packed_generic_adapter();
  ~ldpc_rate_matcher_packed_generic_adapter() override;

  void rate_match(bit_buffer& output, const ldpc_encoder_buffer& input, const codeblock_metadata& cfg) override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl_;
};

/// Packed LDPC rate matcher adapter (AVX2 variant).
class ldpc_rate_matcher_packed_avx2_adapter : public ldpc_rate_matcher
{
public:
  ldpc_rate_matcher_packed_avx2_adapter();
  ~ldpc_rate_matcher_packed_avx2_adapter() override;

  void rate_match(bit_buffer& output, const ldpc_encoder_buffer& input, const codeblock_metadata& cfg) override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl_;
};

} // namespace ocudu
