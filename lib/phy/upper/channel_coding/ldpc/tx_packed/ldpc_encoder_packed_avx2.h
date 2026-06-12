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
using namespace z_data;
using z_data_block = z_data::ldpc_z_data;

// Alignment categories used for runtime dispatch.
// The UNALIGNED case is handled by ldpc_encoder_packed_impl scalar helpers.
enum lift_size_alignment {
  UNALIGNED            = 0, // scalar fallback in ldpc_encoder_packed_impl
  BYTE_ALIGNED_LEQ_256 = 1, // 1 AVX2 register sufficient (256 bits)
  BYTE_ALIGNED_GT_256  = 2  // 2 AVX2 registers required (each 256 bits)
};

// Forward declaration of the free function used by aligned high-rate paths only.
template <high_rate_option option, lift_size_alignment alignment>
void high_rate(const std::vector<z_data_block>& input_vec,
               std::vector<z_data_block>&       output,
               uint16_t                         zc,
               uint32_t                         kbase_val,
               ocudu::bit_buffer&               input_stream,
               const z_mask&                    z_mask);

class ldpc_encoder_packed_avx2 : public ldpc_encoder_packed_impl
{
public:
  using alignment_enum = lift_size_alignment;
  using inner_inv_enum = high_rate_option;

  ldpc_encoder_packed_avx2() = default;

  void encode_core_region(const ocudu::ldpc_encoder::configuration& cfg, ocudu::bit_buffer& input) override;

  bool write_codeblock(ocudu::bit_buffer& dest, uint32_t offset, uint32_t nof_bits) const override;

  template <lift_size_alignment alignment>
  void write_codeblock_impl(ocudu::bit_buffer& dest, uint32_t src_bit_offset, uint32_t nof_bits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  high_rate_option          m_high_rate_option    = BG1_OTHER;
  lift_size_alignment       m_lift_size_alignment = BYTE_ALIGNED_GT_256;
  z_mask                    m_z_mask{};
  std::vector<z_data_block> aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<z_data_block> core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};

  // Typed initialisation (called from encode_core_region)
  void                init(const ocudu::ldpc_encoder::configuration& cfg);
  lift_size_alignment classify_alignment(uint16_t zc) const;

  // ---- AVX2-specific aligned methods ----
  template <lift_size_alignment mode>
  void get_core_parity_bits_generic(ocudu::bit_buffer& input);

  template <lift_size_alignment alignment>
  void encode_core(ocudu::bit_buffer& input_data, ocudu::bit_buffer& output);

  template <lift_size_alignment alignment>
  void compute_extension_nodes(ocudu::bit_buffer& dest,
                               uint32_t           start_node_idx,
                               uint32_t           bit_in_first,
                               uint32_t           total_bits) const;
};
} // namespace ocudu::ldpc::packed
