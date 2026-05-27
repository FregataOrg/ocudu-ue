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
  unsigned get_codeblock_length() const override { return codeblock_len_; }
  void     write_codeblock(span<uint8_t> data, unsigned offset) const override;

  // --- Packed-specific interface (used by the rate matcher) ---

  /// Write \p numBits of the encoded codeblock starting at bit \p offset into \p dest.
  /// Transparently computes extension parity nodes on demand.
  virtual bool write_codeblock(lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const override = 0;

  /// Number of bits in the core region (systematic + 4 core parity, after puncturing).
  uint32_t getCoreRegionBits() const;

protected:
  uint32_t                      m_bg            = 0; ///< Base graph: 1 for BG1, 2 for BG2
  uint16_t                      m_Zc            = 0; ///< Lifting size
  uint32_t                      m_iLS           = 0; ///< Lifting-size set index (0-7)
  const ocudu::ldpc_graph_impl* m_current_graph = nullptr;

  unsigned codeblock_len_ = 0;

  static constexpr unsigned input_buffer_bits =
      (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) * ocudu::ldpc::MAX_LIFTING_SIZE;

  static constexpr unsigned twin_aligned_bits =
      ((ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) *
           ocudu::ldpc::MAX_LIFTING_SIZE +
       ocudu::ldpc::bg_hr_parity_nodes) *
      2;

  ocudu::lsb_static_bit_buffer<input_buffer_bits>                       m_input_dv;
  ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE>         m_coreOutput;
  mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_temp_dv;
  mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_extensionBuf;
  mutable ocudu::lsb_static_bit_buffer<twin_aligned_bits>               m_twin_aligned_data;

  uint32_t m_per_col_byte_offset[(ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes] = {
      0};

  /// Number of systematic (information) base-graph columns.
  uint32_t Kbase() const
  {
    return (m_bg == 1u) ? (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M)
                        : (ocudu::ldpc::BG2_N_FULL - ocudu::ldpc::BG2_M);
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
      entry.setZSize(m_Zc);
    }
    for (auto& entry : parity_inner) {
      entry.setZSize(m_Zc);
    }

    lift_size_alignment         = std::forward<ClassifyFn>(classify_alignment)(m_Zc);
    encode_option_inner_inverse = (m_bg == 1) ? ((m_iLS == 6) ? bg1_ils_eq_6 : bg1_ils_neq_6)
                                              : (((m_iLS == 3) || (m_iLS == 7)) ? bg2_ils_eq_3_7 : bg2_ils_neq_3_7);
    z_mask                      = ZMaskType::fromZSize(m_Zc);
  }

  template <typename ZDataType>
  static std::vector<ZDataType> split_data_into_lift_size_parts(const ocudu::lsb_bit_buffer_view& input_data,
                                                                uint16_t                          lift_size_bits)
  {
    const auto             input_size_bits = input_data.size();
    const auto             num_of_elements = input_size_bits / lift_size_bits;
    std::vector<ZDataType> output{num_of_elements};

    const uint8_t  relevant_bits_high_zdim = lift_size_bits % 8;
    const uint16_t byte_idx_high_zdim      = (lift_size_bits - relevant_bits_high_zdim) / 8;
    const auto     mask_high_zdim          = static_cast<uint8_t>((1 << relevant_bits_high_zdim) - 1);

    for (uint32_t frame_idx = 0; frame_idx != num_of_elements; ++frame_idx) {
      output[frame_idx].setZSize(lift_size_bits);
      const auto bit_idx_src        = lift_size_bits * frame_idx;
      const auto byte_idx_start_src = static_cast<uint32_t>(bit_idx_src / 8);
      const auto byte_idx_end_src   = static_cast<uint32_t>((bit_idx_src + lift_size_bits + 7) / 8);
      uint8_t*   dest_bytes         = reinterpret_cast<uint8_t*>(output[frame_idx].m_data);
      std::copy(&input_data.data()[byte_idx_start_src], &input_data.data()[byte_idx_end_src], dest_bytes);

      const uint8_t bits_to_clear_low = bit_idx_src % 8;
      output[frame_idx].shiftRight(bits_to_clear_low);
      dest_bytes[byte_idx_high_zdim] = dest_bytes[byte_idx_high_zdim] & mask_high_zdim;
    }
    return output;
  }

  template <typename ZDataType, typename ZMaskType, typename DispatchInnerInvFn>
  void get_core_parity_bits_unaligned(ocudu::lsb_bit_buffer_view&   input_vec,
                                      const std::vector<ZDataType>& input_vec_split,
                                      std::vector<ZDataType>&       tmp,
                                      std::vector<ZDataType>&       parity_inner,
                                      const ZMaskType&              z_mask,
                                      DispatchInnerInvFn&&          dispatch_inner_inv)
  {
    for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
      const auto& row = m_current_graph->get_adjacency_row(cn);

      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = m_current_graph->get_lifted_node(cn, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        tmp[cn].circshift_accu_leq64(rotate, input_vec_split[col], data, z_mask);
      }
      tmp[cn].store64(data, z_mask);
    }

    std::forward<DispatchInnerInvFn>(dispatch_inner_inv)(tmp, parity_inner, input_vec);
  }

  template <typename ZDataType, typename ZMaskType, typename DispatchInnerInvFn>
  void encode_core_unaligned(ocudu::lsb_bit_buffer_view& input_data,
                             ocudu::lsb_bit_buffer_view& output,
                             std::vector<ZDataType>&     tmp,
                             std::vector<ZDataType>&     parity_inner,
                             std::vector<ZDataType>&     unaligned_data_and_core_bits,
                             const ZMaskType&            z_mask,
                             DispatchInnerInvFn&&        dispatch_inner_inv)
  {
    auto input_data_split = split_data_into_lift_size_parts<ZDataType>(input_data, m_Zc);
    get_core_parity_bits_unaligned(
        input_data, input_data_split, tmp, parity_inner, z_mask, std::forward<DispatchInnerInvFn>(dispatch_inner_inv));

    const auto punctured_bits  = ocudu::ldpc::bg_punctured_nodes * m_Zc;
    const auto systematic_bits = input_data.size() - punctured_bits;
    const auto parity_bits     = static_cast<uint32_t>(parity_inner.size()) * m_Zc;
    output.zero(systematic_bits + parity_bits);
    output.append_bits(input_data.data(), input_data.size() - punctured_bits, punctured_bits);
    for (const auto& segment : parity_inner) {
      const uint8_t* bytes = reinterpret_cast<const uint8_t*>(segment.m_data);
      output.append_bits(bytes, segment.m_Z_numOfBits);
    }

    unaligned_data_and_core_bits.clear();
    unaligned_data_and_core_bits.reserve(input_data_split.size() + parity_inner.size());
    unaligned_data_and_core_bits.insert(unaligned_data_and_core_bits.end(),
                                        std::make_move_iterator(input_data_split.begin()),
                                        std::make_move_iterator(input_data_split.end()));
    unaligned_data_and_core_bits.insert(unaligned_data_and_core_bits.end(), parity_inner.begin(), parity_inner.end());
  }

  template <typename ZDataType, typename ZMaskType>
  void compute_extension_nodes_unaligned(ocudu::lsb_bit_buffer_view&   dest,
                                         uint32_t                      start_node_idx,
                                         uint32_t                      bit_in_first,
                                         uint32_t                      total_bits,
                                         const std::vector<ZDataType>& unaligned_data_and_core_bits,
                                         const ZMaskType&              z_mask) const
  {
    const auto zc         = m_Zc;
    const auto node_count = (total_bits + bit_in_first + zc - 1) / zc;

    auto remaining = total_bits;
    auto bit_off   = bit_in_first;

    for (auto i = 0u; i != node_count; ++i, bit_off = 0) {
      const auto  node_idx = start_node_idx + i;
      const auto  m        = ocudu::ldpc::bg_hr_parity_nodes + node_idx;
      const auto& row      = m_current_graph->get_adjacency_row(m);

      ZDataType scratch;
      scratch.setZSize(zc);
      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        scratch.circshift_accu_leq64(rotate, unaligned_data_and_core_bits[col], data, z_mask);
      }

      for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
        const uint16_t col    = static_cast<uint16_t>(Kbase() + k);
        const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          continue;
        }
        scratch.circshift_accu_leq64(rotate, unaligned_data_and_core_bits[col], data, z_mask);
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
    const auto core_end = getCoreRegionBits();

    if (offset < core_end) {
      auto core_bits = std::min(num_bits, core_end - offset);
      dest.append_bits(m_coreOutput, core_bits, offset);
      if (core_bits == num_bits) {
        return;
      }
      offset = core_end;
      num_bits -= core_bits;
    }

    const uint32_t zc         = m_Zc;
    const uint32_t ext_offset = offset - core_end;
    std::forward<ComputeExtensionFn>(compute_extension_nodes)(dest, ext_offset / zc, ext_offset % zc, num_bits);
  }

private:
  /// Encode the core codeblock (systematic + core parity bits) into \p codeBlock.
  /// Called internally by encode(). Concrete classes implement this with their typed logic.
  virtual void encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg, lsb_bit_buffer_view& codeBlock) = 0;
};

} // namespace ocudu::ldpc::packed
