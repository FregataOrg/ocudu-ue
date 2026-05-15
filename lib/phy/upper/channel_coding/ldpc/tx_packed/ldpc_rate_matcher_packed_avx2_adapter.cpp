// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Packed LDPC rate matcher adapter — AVX2 variant.

#include "ldpc_encoder_buffer_packed.h"
#include "ldpc_packed_bit_utils.h"
#include "ldpc_packed_helpers.h"
#include "ldpc_rate_matcher_packed_avx2.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_rate_matcher_packed_adapter.h"
#include "ocudu/support/ocudu_assert.h"

using namespace ocudu;

struct ldpc_rate_matcher_packed_avx2_adapter::impl {
  ldpcrt::ldpc_rate_matcher_packed_avx2 rate_matcher;
  ldpcrt::ldpc_packed_bits              rm_temp{ldpcrt::ldpc_parameters::MAX_CB_SIZE_AFTER_RM};
  ldpcrt::ldpc_packed_bits              rm_output{ldpcrt::ldpc_parameters::MAX_CB_SIZE_AFTER_RM};
};

ldpc_rate_matcher_packed_avx2_adapter::ldpc_rate_matcher_packed_avx2_adapter() : pimpl_(std::make_unique<impl>()) {}

ldpc_rate_matcher_packed_avx2_adapter::~ldpc_rate_matcher_packed_avx2_adapter() = default;

void ldpc_rate_matcher_packed_avx2_adapter::rate_match(bit_buffer&                output,
                                                       const ldpc_encoder_buffer& input,
                                                       const codeblock_metadata&  cfg)
{
  auto& d = *pimpl_;

  // Cast to packed buffer and verify tag.
  const auto* packed_buf = static_cast<const ldpc_encoder_buffer_packed*>(&input);
  ocudu_assert(packed_buf->tag() == ldpc_encoder_buffer_packed::PACKED_TAG,
               "ldpc_rate_matcher_packed_avx2 requires an ldpc_encoder_buffer_packed input");

  // Get the ldpcrt packed encoder.
  const ldpcrt::ldpc_encoder_packed* encoder = packed_buf->get_encoder();

  // Build minimal rate-matcher parameters and run.
  const auto rm_params = ldpc_packed_helpers::make_rate_matcher_parameters(cfg, output.size());
  d.rate_matcher.doRateMatching(rm_params, *encoder, d.rm_temp, d.rm_output);

  const unsigned num_bytes = (output.size() + 7) / 8;
  ldpc_bit::reverse_bits_per_byte(output.get_buffer().data(), d.rm_output.getDataPtr(), num_bytes);
}
