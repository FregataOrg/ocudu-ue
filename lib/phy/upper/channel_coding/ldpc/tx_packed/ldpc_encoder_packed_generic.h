// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed generic declarations.

#pragma once
#include "ldpc_encoder_packed_impl.h"
#include "ldpc_z_data_packed_generic.h"

namespace ocudu::ldpc::packed {
// Inner inverse encoding options, mirrored from the AVX2 encoder
enum GenericEncodeOptionInnerInverse {
  GENERIC_BG1_ILS_NEQ_6   = 0,
  GENERIC_BG1_ILS_EQ_6    = 1,
  GENERIC_BG2_ILS_NEQ_3_7 = 2,
  GENERIC_BG2_ILS_EQ_3_7  = 3
};

// Lifting sizes for the generic encoder: unaligned (Z not byte-aligned, Z <= 64)
// or aligned (Z byte-aligned, any size up to 384)
enum GenericLiftSizeAlignment { GENERIC_UNALIGNED = 0, GENERIC_ALIGNED = 1 };

// Forward declaration of the free function used by dispatchInnerInv.
template <GenericEncodeOptionInnerInverse option, GenericLiftSizeAlignment alignment>
void encode_inner_inv_case(const std::vector<GenericZData>& input_vec,
                           std::vector<GenericZData>&       output,
                           uint16_t                         Zc,
                           uint32_t                         kbase_val,
                           ocudu::lsb_bit_buffer_view&      input_stream,
                           const GenericZMask&              zMask);

class ldpc_encoder_packed_generic : public ldpc_encoder_packed_impl
{
public:
  using AlignmentEnum = GenericLiftSizeAlignment;
  using InnerInvEnum  = GenericEncodeOptionInnerInverse;

  ldpc_encoder_packed_generic() = default;

  void encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg,
                           ocudu::lsb_bit_buffer_view&               codeBlock) override;

  bool write_codeblock(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const override;

  template <GenericLiftSizeAlignment alignment>
  void write_codeblock_impl(ocudu::lsb_bit_buffer_view& dest, uint32_t srcBitOffset, uint32_t numBits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  GenericEncodeOptionInnerInverse m_encodeOptionInnerInverse = GENERIC_BG1_ILS_NEQ_6;
  GenericLiftSizeAlignment        m_liftSizeAlignment        = GENERIC_ALIGNED;
  GenericZMask                    m_zMask{};
  std::vector<GenericZData>       aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<GenericZData>       core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<GenericZData>       core_region_z_blocks;

  // Typed initialisation (called from encodeCodeBlockCore)
  void                     init(const ocudu::ldpc_encoder::configuration& cfg);
  GenericLiftSizeAlignment classifyAlignment(uint16_t Zc) const
  {
    return (Zc % 8 == 0) ? GENERIC_ALIGNED : GENERIC_UNALIGNED;
  }

  // Inner inverse dispatch (template — must remain in header)
  template <bool isUnaligned>
  void dispatchInnerInv(std::vector<GenericZData>&  tmp,
                        std::vector<GenericZData>&  parity_inner,
                        ocudu::lsb_bit_buffer_view& inputVec)
  {
    if constexpr (isUnaligned) {
      switch (this->m_encodeOptionInnerInverse) {
        case GENERIC_BG1_ILS_EQ_6:
          encode_inner_inv_case<GENERIC_BG1_ILS_EQ_6, GENERIC_UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case GENERIC_BG1_ILS_NEQ_6:
          encode_inner_inv_case<GENERIC_BG1_ILS_NEQ_6, GENERIC_UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case GENERIC_BG2_ILS_EQ_3_7:
          encode_inner_inv_case<GENERIC_BG2_ILS_EQ_3_7, GENERIC_UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
        case GENERIC_BG2_ILS_NEQ_3_7:
          encode_inner_inv_case<GENERIC_BG2_ILS_NEQ_3_7, GENERIC_UNALIGNED>(
              tmp, parity_inner, this->lifting_size, this->K_base(), inputVec, this->m_zMask);
          break;
      }
    }
  }

  // ---- Generic-specific aligned methods ----
  template <GenericLiftSizeAlignment mode>
  void get_core_parity_bits_generic(ocudu::lsb_bit_buffer_view& inputVec);

  template <GenericEncodeOptionInnerInverse option, GenericLiftSizeAlignment alignment>
  inline void encodeInnerInv(const std::vector<GenericZData>& input_vec,
                             std::vector<GenericZData>&       output,
                             ocudu::lsb_bit_buffer_view&      input_stream)
  {
    encode_inner_inv_case<option, alignment>(
        input_vec, output, this->lifting_size, this->K_base(), input_stream, this->m_zMask);
  }

  template <GenericLiftSizeAlignment alignment>
  void encode_core(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output);

  template <GenericLiftSizeAlignment alignment>
  void compute_extension_nodes(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    startNodeIdx,
                               uint32_t                    bitInFirst,
                               uint32_t                    totalBits) const;
};
} // namespace ocudu::ldpc::packed
