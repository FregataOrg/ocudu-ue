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

  /// Write \p numBits of the encoded codeblock starting at bit \p offset into \p dest.
  /// Transparently computes extension parity nodes on demand.
  virtual bool write_codeblock(lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const override = 0;

  /// Number of bits in the core region (systematic + 4 core parity, after puncturing).
  uint32_t get_nof_bits_core_region() const;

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
  uint32_t K_base() const
  {
    return current_graph->get_nof_BG_var_nodes_full() - current_graph->get_nof_BG_check_nodes();
  }

  /// Initialize non-typed encoder state from a configuration.
  /// Called by each concrete encoder's init() before typed initialization.
  void init_state(const ocudu::ldpc_encoder::configuration& cfg);

  template <typename ZDataType, typename AlignmentEnum, typename InnerInvEnum, typename ZMaskType, typename ClassifyFn>
  void init_typed_state(const ocudu::ldpc_encoder::configuration& cfg,
                        std::vector<ZDataType>&                   tmp,
                        std::vector<ZDataType>&                   parity_inner,
                        AlignmentEnum&                            lift_size_alignment,
                        InnerInvEnum&                             encode_option_inner_inverse,
                        ZMaskType&                                z_mask,
                        ClassifyFn&&                              classify_alignment,
                        InnerInvEnum                              bg1_ils_eq_6,
                        InnerInvEnum                              bg1_ils_neq_6,
                        InnerInvEnum                              bg2_ils_eq_3_7,
                        InnerInvEnum                              bg2_ils_neq_3_7)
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
    encode_option_inner_inverse =
        (base_graph == ocudu::ldpc_base_graph_type::BG1)
            ? ((lifting_index == 6) ? bg1_ils_eq_6 : bg1_ils_neq_6)
            : (((lifting_index == 3) || (lifting_index == 7)) ? bg2_ils_eq_3_7 : bg2_ils_neq_3_7);
    z_mask = ZMaskType::from_z_size(lifting_size);
  }

  template <typename ZDataType>
  std::vector<ZDataType> convert_into_z_blocks(const ocudu::lsb_bit_buffer_view& input)
  {
    std::vector<ZDataType>                                      output{K_base()};
    ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_LIFTING_SIZE> z_block_bits;
    for (uint32_t k = 0; k != K_base(); ++k) {
      output[k].resize_z(lifting_size);
      input.extract_bits_to(z_block_bits, lifting_size * k, lifting_size);
      std::memcpy(reinterpret_cast<uint8_t*>(output[k].m_data), z_block_bits.data(), z_block_bits.get_buffer().size());
    }
    return output;
  }

  template <typename ZDataType, typename ZMaskType, typename DispatchInnerInvFn>
  void get_core_parity_bits_unaligned(ocudu::lsb_bit_buffer_view&   input,
                                      const std::vector<ZDataType>& input_z_blocks,
                                      std::vector<ZDataType>&       aux_z_blocks,
                                      std::vector<ZDataType>&       core_parity_z_blocks,
                                      const ZMaskType&              z_mask,
                                      DispatchInnerInvFn&&          dispatch_inner_inv)
  {
    for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
      const auto& row = current_graph->get_adjacency_row(cn);

      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = current_graph->get_lifted_node(cn, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        aux_z_blocks[cn].circshift_accu_leq64(rotate, input_z_blocks[col], data, z_mask);
      }
      aux_z_blocks[cn].store64(data, z_mask);
    }

    std::forward<DispatchInnerInvFn>(dispatch_inner_inv)(aux_z_blocks, core_parity_z_blocks, input);
  }

  template <typename ZDataType, typename ZMaskType, typename DispatchInnerInvFn>
  void encode_core_unaligned(ocudu::lsb_bit_buffer_view& input,
                             ocudu::lsb_bit_buffer_view& output,
                             std::vector<ZDataType>&     aux_z_blocks,
                             std::vector<ZDataType>&     core_parity_z_blocks,
                             std::vector<ZDataType>&     core_region_z_blocks,
                             const ZMaskType&            z_mask,
                             DispatchInnerInvFn&&        dispatch_inner_inv)
  {
    auto input_z_blocks = convert_into_z_blocks<ZDataType>(input);
    get_core_parity_bits_unaligned(input,
                                   input_z_blocks,
                                   aux_z_blocks,
                                   core_parity_z_blocks,
                                   z_mask,
                                   std::forward<DispatchInnerInvFn>(dispatch_inner_inv));

    output.zero(input.size() + (ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes) * lifting_size);
    unsigned nof_punctured_bits = ocudu::ldpc::bg_punctured_nodes * lifting_size;
    output.append_bits(input.data(), input.size() - nof_punctured_bits, nof_punctured_bits);
    for (const auto& segment : core_parity_z_blocks) {
      output.append_bits(reinterpret_cast<const uint8_t*>(segment.m_data), segment.m_Z_numOfBits);
    }

    core_region_z_blocks = std::move(input_z_blocks);
    core_region_z_blocks.insert(core_region_z_blocks.end(), core_parity_z_blocks.begin(), core_parity_z_blocks.end());
  }

  template <typename ZDataType, typename ZMaskType>
  void compute_extension_nodes_unaligned(ocudu::lsb_bit_buffer_view&   dest,
                                         uint32_t                      start_node_idx,
                                         uint32_t                      bit_in_first,
                                         uint32_t                      total_bits,
                                         const std::vector<ZDataType>& core_region_z_blocks,
                                         const ZMaskType&              z_mask) const
  {
    const auto zc         = lifting_size;
    const auto node_count = (total_bits + bit_in_first + zc - 1) / zc;

    auto remaining = total_bits;
    auto bit_off   = bit_in_first;

    for (auto i = 0u; i != node_count; ++i, bit_off = 0) {
      const auto  node_idx = start_node_idx + i;
      const auto  m        = ocudu::ldpc::bg_hr_parity_nodes + node_idx;
      const auto& row      = current_graph->get_adjacency_row(m);

      ZDataType scratch;
      scratch.resize_z(zc);
      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        scratch.circshift_accu_leq64(rotate, core_region_z_blocks[col], data, z_mask);
      }

      for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
        const uint16_t col    = static_cast<uint16_t>(K_base() + k);
        const uint16_t rotate = current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          continue;
        }
        scratch.circshift_accu_leq64(rotate, core_region_z_blocks[col], data, z_mask);
      }

      scratch.store64(data, z_mask);

      alignas(64) uint8_t node_buf[64];
      std::memcpy(node_buf, reinterpret_cast<const uint8_t*>(scratch.m_data), (zc + 7) / 8);

      uint32_t count = std::min(remaining, zc - bit_off);
      dest.append_bits(node_buf, count, bit_off);
      remaining -= count;
    }
  }

  template <typename ComputeExtensionFn>
  void write_codeblock_unaligned(ocudu::lsb_bit_buffer_view& dest,
                                 uint32_t                    offset,
                                 uint32_t                    num_bits,
                                 ComputeExtensionFn&&        compute_extension_nodes) const
  {
    const auto core_end = get_nof_bits_core_region();

    if (offset < core_end) {
      auto core_bits = std::min(num_bits, core_end - offset);
      dest.append_bits(m_coreOutput, core_bits, offset);
      if (core_bits == num_bits) {
        return;
      }
      offset = core_end;
      num_bits -= core_bits;
    }

    const uint32_t zc         = lifting_size;
    const uint32_t ext_offset = offset - core_end;
    std::forward<ComputeExtensionFn>(compute_extension_nodes)(dest, ext_offset / zc, ext_offset % zc, num_bits);
  }

private:
  /// Encode the core codeblock (systematic + core parity bits) into \p codeBlock.
  /// Called internally by encode(). Concrete classes implement this with their typed logic.
  virtual void encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg, lsb_bit_buffer_view& codeBlock) = 0;
};

} // namespace ocudu::ldpc::packed
