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
// define encoding options for inner inverse encoding
// based on base graph and lifting size index, this step is slightly different for a few parameter sets
enum EncodeOptionInnerInverse { BG1_ILS_NEQ_6 = 0, BG1_ILS_EQ_6 = 1, BG2_ILS_NEQ_3_7 = 2, BG2_ILS_EQ_3_7 = 3 };

// lifting sizes are either unaligned, byte-aligned <= 256, or byte-aligned > 256
// encoder shall use different routines for these three cases, in order to optimize performance separately
enum LiftSizeAlignment {
  UNALIGNED            = 0, // all non byte-aligned lifting sizes are lower than 64 => 1 uint64 sufficient
  BYTE_ALIGNED_LEQ_256 = 1, // 1 AVX2 register sufficient (256 bits)
  BYTE_ALIGNED_GT_256  = 2  // 2 AVX2 registers required (each 256 bits)
};

// Forward declaration of the free function used by dispatchInnerInv.
template <EncodeOptionInnerInverse option, LiftSizeAlignment alignment>
void encode_inner_inv_case(const std::vector<LdpcZData>& input_vec,
                           std::vector<LdpcZData>&       output,
                           uint16_t                      Zc,
                           uint32_t                      kbase_val,
                           ocudu::lsb_bit_buffer_view&   input_stream,
                           const ZMask&                  zMask);

class ldpc_encoder_packed_avx2 : public ldpc_encoder_packed_impl
{
public:
  using AlignmentEnum = LiftSizeAlignment;
  using InnerInvEnum  = EncodeOptionInnerInverse;

  ldpc_encoder_packed_avx2() = default;

  void encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg,
                           ocudu::lsb_bit_buffer_view&               codeBlock) override;

  bool write_codeblock(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const override;

  template <LiftSizeAlignment alignment>
  void write_codeblock_impl(ocudu::lsb_bit_buffer_view& dest, uint32_t srcBitOffset, uint32_t numBits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  EncodeOptionInnerInverse m_encodeOptionInnerInverse = BG1_ILS_NEQ_6;
  LiftSizeAlignment        m_liftSizeAlignment        = BYTE_ALIGNED_GT_256;
  ZMask                    m_zMask{};
  std::vector<LdpcZData>   aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<LdpcZData>   core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<LdpcZData>   core_region_z_blocks{ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M +
                                              ocudu::ldpc::bg_hr_parity_nodes};

  // Typed initialisation (called from encodeCodeBlockCore)
  void              init(const ocudu::ldpc_encoder::configuration& cfg);
  LiftSizeAlignment classify_alignment(uint16_t Zc) const
  {
    return (Zc > 256) ? BYTE_ALIGNED_GT_256 : (Zc % 8 == 0) ? BYTE_ALIGNED_LEQ_256 : UNALIGNED;
  }

  // Inner inverse dispatch (template — must remain in header)
  template <bool isUnaligned>
  void dispatchInnerInv(std::vector<LdpcZData>&     tmp,
                        std::vector<LdpcZData>&     parity_inner,
                        ocudu::lsb_bit_buffer_view& inputVec)
  {
    if constexpr (isUnaligned) {
      switch (this->m_encodeOptionInnerInverse) {
        case BG1_ILS_EQ_6:
          encode_inner_inv_case<BG1_ILS_EQ_6, UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case BG1_ILS_NEQ_6:
          encode_inner_inv_case<BG1_ILS_NEQ_6, UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case BG2_ILS_EQ_3_7:
          encode_inner_inv_case<BG2_ILS_EQ_3_7, UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case BG2_ILS_NEQ_3_7:
          encode_inner_inv_case<BG2_ILS_NEQ_3_7, UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
      }
    }
  }

  // ---- AVX2-specific aligned methods ----
  template <LiftSizeAlignment mode>
  void get_core_parity_bits_generic(ocudu::lsb_bit_buffer_view& inputVec);

  template <EncodeOptionInnerInverse option, LiftSizeAlignment alignment>
  inline void encodeInnerInv(const std::vector<LdpcZData>& input_vec,
                             std::vector<LdpcZData>&       output,
                             ocudu::lsb_bit_buffer_view&   input_stream)
  {
    encode_inner_inv_case<option, alignment>(
        input_vec, output, this->lifting_size, this->K_base(), input_stream, this->m_zMask);
  }

  template <LiftSizeAlignment alignment>
  void encode_core(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output);

  template <LiftSizeAlignment alignment>
  void compute_extension_nodes(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    startNodeIdx,
                               uint32_t                    bitInFirst,
                               uint32_t                    totalBits) const;
};
} // namespace ocudu::ldpc::packed
