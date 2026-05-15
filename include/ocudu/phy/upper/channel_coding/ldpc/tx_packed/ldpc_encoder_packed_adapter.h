// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Adapter classes exposing ldpcrt packed encoders through the OCUDU ldpc_encoder interface.
#pragma once

#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include <memory>

namespace ocudu {

/// Packed LDPC encoder adapter (generic / non-SIMD variant).
class ldpc_encoder_packed_generic_adapter : public ldpc_encoder
{
public:
  ldpc_encoder_packed_generic_adapter();
  ~ldpc_encoder_packed_generic_adapter() override;

  const ldpc_encoder_buffer& encode(const bit_buffer& input, const configuration& cfg) override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl_;
};

/// Packed LDPC encoder adapter (AVX2 variant).
class ldpc_encoder_packed_avx2_adapter : public ldpc_encoder
{
public:
  ldpc_encoder_packed_avx2_adapter();
  ~ldpc_encoder_packed_avx2_adapter() override;

  const ldpc_encoder_buffer& encode(const bit_buffer& input, const configuration& cfg) override;

private:
  struct impl;
  std::unique_ptr<impl> pimpl_;
};

} // namespace ocudu
