// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed avx2 declarations.

#pragma once
#include "ldpc_encoder_packed_impl.h"
#include "ldpc_z_data_packed_avx2.h"
#include <immintrin.h>

namespace ocudu::ldpc::packed {
using namespace ldpc_z_data;

// Alignment categories used for runtime dispatch.
// The UNALIGNED case is handled by ldpc_encoder_packed_impl scalar helpers.
enum LiftSizeAlignment {
  UNALIGNED            = 0, // scalar fallback in ldpc_encoder_packed_impl
  BYTE_ALIGNED_LEQ_256 = 1, // 1 AVX2 register sufficient (256 bits)
  BYTE_ALIGNED_GT_256  = 2  // 2 AVX2 registers required (each 256 bits)
};

// Forward declaration of the free function used by aligned high-rate paths only.
template <high_rate_option option, LiftSizeAlignment alignment>
void high_rate(const std::vector<LdpcZData>& input_vec,
               std::vector<LdpcZData>&       output,
               uint16_t                      Zc,
               uint32_t                      kbase_val,
               ocudu::lsb_bit_buffer_view&   input_stream,
               const ZMask&                  zMask);

class ldpc_encoder_packed_avx2 : public ldpc_encoder_packed_impl
{
public:
  using AlignmentEnum = LiftSizeAlignment;
  using InnerInvEnum  = high_rate_option;

  ldpc_encoder_packed_avx2() = default;

  void encode_core_region(const ocudu::ldpc_encoder::configuration& cfg, ocudu::lsb_bit_buffer_view& input) override;

  bool write_codeblock(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t nof_bits) const override;

  template <LiftSizeAlignment alignment>
  void write_codeblock_impl(ocudu::lsb_bit_buffer_view& dest, uint32_t srcBitOffset, uint32_t nof_bits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  high_rate_option       m_highRateOption    = BG1_OTHER;
  LiftSizeAlignment      m_liftSizeAlignment = BYTE_ALIGNED_GT_256;
  ZMask                  m_zMask{};
  std::vector<LdpcZData> aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<LdpcZData> core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};

  // Typed initialisation (called from encode_core_region)
  void              init(const ocudu::ldpc_encoder::configuration& cfg);
  LiftSizeAlignment classify_alignment(uint16_t Zc) const;

  // ---- AVX2-specific aligned methods ----
  template <LiftSizeAlignment mode>
  void get_core_parity_bits_generic(ocudu::lsb_bit_buffer_view& input);

  template <LiftSizeAlignment alignment>
  void encode_core(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output);

  template <LiftSizeAlignment alignment>
  void compute_extension_nodes(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    startNodeIdx,
                               uint32_t                    bitInFirst,
                               uint32_t                    totalBits) const;
};
} // namespace ocudu::ldpc::packed
