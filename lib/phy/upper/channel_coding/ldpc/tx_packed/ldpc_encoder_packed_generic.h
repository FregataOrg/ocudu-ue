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
enum GenericLiftSizeAlignment { GENERIC_UNALIGNED = 0, GENERIC_ALIGNED = 1 };

// Forward declaration of the free function used by aligned high-rate paths only.
template <high_rate_option option, GenericLiftSizeAlignment alignment>
void high_rate(const std::vector<GenericZData>& input_vec,
               std::vector<GenericZData>&       output,
               uint16_t                         Zc,
               uint32_t                         kbase_val,
               ocudu::lsb_bit_buffer_view&      input_stream,
               const GenericZMask&              zMask);

class ldpc_encoder_packed_generic : public ldpc_encoder_packed_impl
{
public:
  using AlignmentEnum = GenericLiftSizeAlignment;
  using InnerInvEnum  = high_rate_option;

  ldpc_encoder_packed_generic() = default;

  void encode_core_region(const ocudu::ldpc_encoder::configuration& cfg, ocudu::lsb_bit_buffer_view& input) override;

  bool write_codeblock(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t nof_bits) const override;

  template <GenericLiftSizeAlignment alignment>
  void write_codeblock_impl(ocudu::lsb_bit_buffer_view& dest, uint32_t srcBitOffset, uint32_t nof_bits) const;

private:
  // Typed members (formerly in CRTP base, now owned by this concrete class)
  high_rate_option          m_highRateOption    = BG1_OTHER;
  GenericLiftSizeAlignment  m_liftSizeAlignment = GENERIC_ALIGNED;
  GenericZMask              m_zMask{};
  std::vector<GenericZData> aux_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<GenericZData> core_parity_z_blocks{ocudu::ldpc::bg_hr_parity_nodes};

  // Typed initialisation (called from encode_core_region)
  void                     init(const ocudu::ldpc_encoder::configuration& cfg);
  GenericLiftSizeAlignment classify_alignment(uint16_t zc) const;

  // ---- Generic-specific aligned methods ----
  template <GenericLiftSizeAlignment mode>
  void get_core_parity_bits_generic(ocudu::lsb_bit_buffer_view& input);

  template <GenericLiftSizeAlignment alignment>
  void encode_core(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output);

  template <GenericLiftSizeAlignment alignment>
  void compute_extension_nodes(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    startNodeIdx,
                               uint32_t                    bitInFirst,
                               uint32_t                    totalBits) const;
};
} // namespace ocudu::ldpc::packed
