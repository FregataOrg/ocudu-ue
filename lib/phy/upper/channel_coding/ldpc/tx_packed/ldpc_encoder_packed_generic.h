// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed generic declarations.

#pragma once
#include "ldpc_encoder_packed_impl.h"
#include "ldpc_z_data_packed_generic.h"

namespace ocudu::ldpc::packed {
// Alignment categories used for runtime dispatch.
// The GENERIC_UNALIGNED case is handled by ldpc_encoder_packed_impl scalar helpers.
enum generic_lift_size_alignment { GENERIC_UNALIGNED = 0, GENERIC_ALIGNED = 1 };

// Forward declaration of the free function used by aligned high-rate paths only.
template <high_rate_option option, generic_lift_size_alignment alignment>
void high_rate(const std::vector<generic_z_data>& input_vec,
               std::vector<generic_z_data>&       output,
               uint16_t                           zc,
               uint32_t                           kbase_val,
               ocudu::bit_buffer&                 input_stream,
               const generic_z_mask&              z_mask);

class ldpc_encoder_packed_generic : public ldpc_encoder_packed_impl
{
public:
  using alignment_enum = generic_lift_size_alignment;
  using inner_inv_enum = high_rate_option;

  ldpc_encoder_packed_generic() = default;

  void encode_core_region(const ocudu::ldpc_encoder::configuration& cfg, ocudu::bit_buffer& input) override;

  bool write_codeblock(ocudu::bit_buffer& dest, uint32_t offset, uint32_t nof_bits) const override;

  template <generic_lift_size_alignment alignment>
  void write_codeblock_impl(ocudu::bit_buffer& dest, uint32_t src_bit_offset, uint32_t nof_bits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  high_rate_option            m_high_rate_option    = BG1_OTHER;
  generic_lift_size_alignment m_lift_size_alignment = GENERIC_ALIGNED;
  generic_z_mask              m_z_mask{};
  std::vector<generic_z_data> aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<generic_z_data> core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};

  // Typed initialisation (called from encode_core_region)
  void                        init(const ocudu::ldpc_encoder::configuration& cfg);
  generic_lift_size_alignment classify_alignment(uint16_t zc) const;

  // ---- Generic-specific aligned methods ----
  template <generic_lift_size_alignment mode>
  void get_core_parity_bits_generic(ocudu::bit_buffer& input);

  template <generic_lift_size_alignment alignment>
  void encode_core(ocudu::bit_buffer& input_data, ocudu::bit_buffer& output);

  template <generic_lift_size_alignment alignment>
  void compute_extension_nodes(ocudu::bit_buffer& dest,
                               uint32_t           start_node_idx,
                               uint32_t           bit_in_first,
                               uint32_t           total_bits) const;
};
} // namespace ocudu::ldpc::packed
