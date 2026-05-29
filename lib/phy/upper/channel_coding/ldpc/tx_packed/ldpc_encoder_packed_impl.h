// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Non-template abstract base class for packed LDPC encoders.
///
/// Merges what was previously two classes — the abstract interface
/// (ldpc_encoder_packed, in include/) and the CRTP shared-implementation base
/// (ldpc_encoder_packed_base, in lib/) — into one non-template class.
/// Concrete encoders (ldpc_encoder_packed_generic, ldpc_encoder_packed_avx2)
/// inherit from this class directly.

#pragma once

#include "../ldpc_graph_impl.h"
#include "../ldpc_luts_impl.h"
#include "ocudu/adt/bit_buffer.h"
#include "ocudu/adt/lsb_bit_buffer.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

namespace ocudu::ldpc::packed {

using lsb_bit_buffer_view = ocudu::lsb_bit_buffer_view;

/// Inner inverse/high-rate option selected from base graph and lifting index.
enum high_rate_option { BG1_OTHER = 0, BG1_I6 = 1, BG2_OTHER = 2, BG2_I3_7 = 3 };

/// \brief Non-template abstract base for packed LDPC encoders.
///
/// Inherits both ldpc_encoder and ldpc_encoder_buffer directly.
/// Holds all non-ZDataType-typed state and implements all non-typed methods.
/// Concrete encoders add their typed members and implement the two pure virtuals.
class ldpc_encoder_packed_impl : public ocudu::ldpc_encoder, public ocudu::ldpc_encoder_buffer
{
public:
  ~ldpc_encoder_packed_impl() override = default;

  // --- ldpc_encoder interface ---
  const ldpc_encoder_buffer& encode(const bit_buffer& input, const ldpc_encoder::configuration& cfg) override;

  // --- ldpc_encoder_buffer interface ---
  unsigned get_codeblock_length() const override;
  void     write_codeblock(span<uint8_t> data, unsigned offset) const override;

  // --- Packed-specific interface (used by the rate matcher) ---

  /// Write \p nof_bits of the encoded codeblock starting at bit \p offset into \p dest.
  /// Transparently computes extension parity nodes on demand.
  virtual bool write_codeblock(lsb_bit_buffer_view& dest, uint32_t offset, uint32_t nof_bits) const override = 0;

  /// Number of bits in the core region (systematic + 4 core parity, after puncturing).
  uint32_t get_nof_bits_core_region() const
  {
    return (K_base() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes) * lifting_size;
  }

protected:
  ocudu::ldpc_base_graph_type   base_graph    = ocudu::ldpc_base_graph_type::BG1; ///< Base graph.
  uint16_t                      lifting_size  = 0;                                ///< Lifting size
  const ocudu::ldpc_graph_impl* current_graph = nullptr;

  static constexpr unsigned NOF_INPUT_BITS =
      (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) * ocudu::ldpc::MAX_LIFTING_SIZE;

  static constexpr unsigned NOF_TWIN_ALIGNED_BITS =
      ((ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) *
       ocudu::ldpc::MAX_LIFTING_SIZE) *
      2;

  ocudu::lsb_static_bit_buffer<NOF_INPUT_BITS>                          m_input_dv;
  ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE>         m_coreOutput;
  mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> aux;
  mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_extensionBuf;
  mutable ocudu::lsb_static_bit_buffer<NOF_TWIN_ALIGNED_BITS>           m_twin_aligned_data;

  uint32_t per_col_byte_offset[(ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes] = {0};

  /// Number of systematic (information) base-graph columns.
  /// Number of systematic (information) base-graph columns.
  inline uint32_t K_base() const
  {
    return current_graph->get_nof_BG_var_nodes_full() - current_graph->get_nof_BG_check_nodes();
  }

  /// Initialize non-typed encoder state from a configuration.
  /// Called by each concrete encoder's init() before typed initialization.
  inline void init_state(const ocudu::ldpc_encoder::configuration& cfg)
  {
    base_graph   = cfg.base_graph;
    lifting_size = static_cast<uint16_t>(cfg.lifting_size);

    const uint32_t bytes_per_zc = lifting_size / 8;
    for (uint32_t col = 0; col != (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes;
         ++col) {
      per_col_byte_offset[col] = col * bytes_per_zc;
    }

    const uint8_t  pos  = ocudu::ldpc::get_lifting_size_position(cfg.lifting_size);
    const unsigned skip = (base_graph == ocudu::ldpc_base_graph_type::BG2) ? ocudu::ldpc::NOF_LIFTING_SIZES : 0;
    current_graph       = &ocudu::ldpc::graph_array[skip + pos];
  }

  template <typename ZDataType, typename AlignmentEnum, typename InnerInvEnum, typename ZMaskType, typename ClassifyFn>
  inline void init_typed_state(const ocudu::ldpc_encoder::configuration& cfg,
                               std::vector<ZDataType>&                   tmp,
                               std::vector<ZDataType>&                   parity_inner,
                               AlignmentEnum&                            lift_size_alignment,
                               InnerInvEnum&                             high_rate_option,
                               ZMaskType&                                z_mask,
                               ClassifyFn&&                              classify_alignment)
  {
    init_state(cfg);

    for (auto& entry : tmp) {
      entry.resize_z(lifting_size);
    }
    for (auto& entry : parity_inner) {
      entry.resize_z(lifting_size);
    }

    const uint8_t lifting_index = current_graph->get_lifting_index();

    lift_size_alignment = std::forward<ClassifyFn>(classify_alignment)(lifting_size);
    high_rate_option    = (base_graph == ocudu::ldpc_base_graph_type::BG1)
                              ? ((lifting_index == 6) ? BG1_I6 : BG1_OTHER)
                              : (((lifting_index == 3) || (lifting_index == 7)) ? BG2_I3_7 : BG2_OTHER);
    z_mask              = ZMaskType::from_z_size(lifting_size);
  }

  /// Encode the unaligned core-region path (Zc not byte aligned).
  void encode_core_unaligned(ocudu::lsb_bit_buffer_view& input,
                             ocudu::lsb_bit_buffer_view& output,
                             high_rate_option            high_rate_mode);

  /// Write unaligned extension bits using base-owned unaligned core-region state.
  void write_codeblock_unaligned(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t nof_bits) const;

  std::vector<uint64_t> unaligned_aux_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<uint64_t> unaligned_core_parity_blocks{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<uint64_t> unaligned_core_region_blocks;

  void convert_input_into_unaligned_blocks(const ocudu::lsb_bit_buffer_view& input,
                                           std::vector<uint64_t>&            output_blocks) const;
  void compute_core_parity_unaligned(const std::vector<uint64_t>& input_blocks,
                                     std::vector<uint64_t>&       core_parity_blocks,
                                     high_rate_option             high_rate_mode);
  void compute_extension_nodes_unaligned(ocudu::lsb_bit_buffer_view&  dest,
                                         uint32_t                     start_node_idx,
                                         uint32_t                     bit_in_first,
                                         uint32_t                     total_bits,
                                         const std::vector<uint64_t>& core_region_blocks) const;

private:
  /// Encode the core codeblock (systematic + core parity bits) into \p input.
  /// Called internally by encode(). Concrete classes implement this with their typed logic.
  virtual void encode_core_region(const ocudu::ldpc_encoder::configuration& cfg, lsb_bit_buffer_view& input) = 0;
};

} // namespace ocudu::ldpc::packed
