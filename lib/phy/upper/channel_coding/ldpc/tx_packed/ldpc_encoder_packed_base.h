// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed base declarations.

#pragma once

#include "../ldpc_graph_impl.h"
#include "../ldpc_luts_impl.h"
#include "ocudu/adt/bit_buffer.h"
#include "ocudu/adt/lsb_bit_buffer.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iterator>
#include <vector>

namespace ocudu::ldpc::packed {
// ------------------------------------------------------------------
// Traits must be specialized for each Derived encoder BEFORE the class
// definition, to break the CRTP incomplete-type cycle.
//
// Each specialization must provide:
//   using ZDataType     = ...;
//   using ZMaskType     = ...;
//   using AlignmentEnum = ...;
//   using InnerInvEnum  = ...;
// ------------------------------------------------------------------
template <typename Derived>
struct ldpc_encoder_traits; // primary template — intentionally undefined

// ------------------------------------------------------------------
// CRTP base for packed LDPC encoders.
// ------------------------------------------------------------------
template <typename Derived>
class ldpc_encoder_packed_base : public ldpc_encoder_packed
{
protected:
  using Traits        = ldpc_encoder_traits<Derived>;
  using ZDataType     = typename Traits::ZDataType;
  using ZMaskType     = typename Traits::ZMaskType;
  using AlignmentEnum = typename Traits::AlignmentEnum;
  using InnerInvEnum  = typename Traits::InnerInvEnum;

  // ---- shared member data (set by init()) ----
  InnerInvEnum            m_encodeOptionInnerInverse;
  AlignmentEnum           m_liftSizeAlignment;
  ZMaskType               m_zMask;
  uint16_t                m_Zc  = 0;     ///< Lifting size
  uint32_t                m_bg  = 0;     ///< Base graph: 1 for BG1, 2 for BG2
  uint32_t                m_iLS = 0;     ///< Lifting-size set index (0-7)
  const ocudu::ldpc_graph_impl* m_current_graph = nullptr;

  /// Number of systematic (information) base-graph columns.
  uint32_t Kbase() const
  {
    return (m_bg == 1u) ? (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M)
                        : (ocudu::ldpc::BG2_N_FULL - ocudu::ldpc::BG2_M);
  }

    static constexpr unsigned input_buffer_bits =
      (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) *
      ocudu::ldpc::MAX_LIFTING_SIZE;
    static constexpr unsigned twin_aligned_bits =
      ((ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M + ocudu::ldpc::bg_hr_parity_nodes) *
         ocudu::ldpc::MAX_LIFTING_SIZE +
       ocudu::ldpc::bg_hr_parity_nodes) *
      2;

  std::vector<ZDataType>   m_tmp{ocudu::ldpc::bg_hr_parity_nodes};
  std::vector<ZDataType>   m_parity_inner{ocudu::ldpc::bg_hr_parity_nodes};
    ocudu::lsb_static_bit_buffer<input_buffer_bits> m_input_dv;
  unsigned codeblock_len_ = 0;
    ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_coreOutput;
    mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_temp_dv;
    mutable ocudu::lsb_static_bit_buffer<ocudu::ldpc::MAX_CODEBLOCK_SIZE> m_extensionBuf;
    mutable ocudu::lsb_static_bit_buffer<twin_aligned_bits>               m_twin_aligned_data;
  std::vector<ZDataType> m_unalignedDataAndCoreBits;
  uint32_t m_per_col_byte_offset[(ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes] = {
      0};

  // ---- helpers ----
  Derived&       derived() { return static_cast<Derived&>(*this); }
  const Derived& derived() const { return static_cast<const Derived&>(*this); }

public:
  const ldpc_encoder_buffer& encode(const bit_buffer& input, const ldpc_encoder::configuration& cfg) override
  {
    const unsigned num_bits  = static_cast<unsigned>(input.size());
    const unsigned num_bytes = (num_bits + 7U) / 8U;
    ocuduvec::reverse_bits_per_byte(m_input_dv.data(), input.get_buffer().data(), num_bytes);
    m_input_dv.resize(num_bits);

    derived().encodeCodeBlockCore(cfg, m_input_dv);

    static constexpr unsigned base_total_cols[2] = {66, 50};
    const unsigned            bg_idx             = (cfg.base_graph == ldpc_base_graph_type::BG1) ? 0 : 1;
    codeblock_len_ = base_total_cols[bg_idx] * static_cast<unsigned>(cfg.lifting_size);

    return *this;
  }

  unsigned get_codeblock_length() const override { return codeblock_len_; }

  void write_codeblock(span<uint8_t> data, unsigned offset) const override
  {
    m_temp_dv.zero(data.size());
    derived().write_codeblock(m_temp_dv, offset, data.size());
    uint8_t* ptr       = m_temp_dv.data();
    unsigned num_bytes = (data.size() + 7U) / 8U;
    ocuduvec::reverse_bits_per_byte({ptr, num_bytes});
    bit_buffer packed = bit_buffer::from_bytes({ptr, num_bytes}).first(data.size());
    ocuduvec::bit_unpack(data, packed);
  }

  // ---- shared implementations ----

  void initBuffers()
  {
    for (auto& entry : m_tmp)
      entry.setZSize(m_Zc);
    for (auto& entry : m_parity_inner)
      entry.setZSize(m_Zc);
  }

  /// Initialise encoder state from an OCUDU encoder configuration.
  /// Called internally at the start of encodeCodeBlockCore().
  void init(const ocudu::ldpc_encoder::configuration& cfg)
  {
    m_bg  = (cfg.base_graph == ocudu::ldpc_base_graph_type::BG1) ? 1u : 2u;
    m_Zc  = static_cast<uint16_t>(cfg.lifting_size);
    m_iLS = ocudu::ldpc::get_lifting_index(cfg.lifting_size);

    initBuffers();
    m_liftSizeAlignment = derived().classifyAlignment(m_Zc);
    uint32_t bytesPerZc = m_Zc / 8;
    for (uint32_t col = 0; col != (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes; ++col)
      m_per_col_byte_offset[col] = col * bytesPerZc;

    m_encodeOptionInnerInverse =
        (m_bg == 1)
            ? ((m_iLS == 6) ? Derived::INV_BG1_ILS_EQ_6 : Derived::INV_BG1_ILS_NEQ_6)
            : (((m_iLS == 3) | (m_iLS == 7)) ? Derived::INV_BG2_ILS_EQ_3_7 : Derived::INV_BG2_ILS_NEQ_3_7);
    const uint8_t pos  = ocudu::ldpc::get_lifting_size_position(cfg.lifting_size);
    const unsigned skip = (m_bg == 2) ? ocudu::ldpc::NOF_LIFTING_SIZES : 0;
    m_current_graph     = &ocudu::ldpc::graph_array[skip + pos];
    m_zMask             = ZMaskType::fromZSize(m_Zc);
  }

  static std::vector<ZDataType> splitDataIntoLiftSizeParts(const ocudu::lsb_bit_buffer_view& inputData, uint16_t liftSizeBits)
  {
    const auto             inputSizeBits = inputData.size();
    const auto             numOfElements = inputSizeBits / liftSizeBits;
    std::vector<ZDataType> output{numOfElements};

    const uint8_t  relevantBitsHighZdim = liftSizeBits % 8;
    const uint16_t byteIdxHighZdim      = (liftSizeBits - relevantBitsHighZdim) / 8;
    const auto     maskHighZdim         = static_cast<uint8_t>((1 << relevantBitsHighZdim) - 1);

    for (uint32_t frameIdx = 0; frameIdx != numOfElements; ++frameIdx) {
      output[frameIdx].setZSize(liftSizeBits);
      const auto bitIdxSrc       = liftSizeBits * frameIdx;
      const auto byteIdxStartSrc = static_cast<uint32_t>(bitIdxSrc / 8);
      const auto byteIdxEndSrc   = static_cast<uint32_t>((bitIdxSrc + liftSizeBits + 7) / 8);
      uint8_t*   destBytes       = reinterpret_cast<uint8_t*>(output[frameIdx].m_data);
      std::copy(&inputData.data()[byteIdxStartSrc], &inputData.data()[byteIdxEndSrc], destBytes);

      const uint8_t bitsToClearLow = bitIdxSrc % 8;
      output[frameIdx].shiftRight(bitsToClearLow);
      destBytes[byteIdxHighZdim] = destBytes[byteIdxHighZdim] & maskHighZdim;
    }
    return output;
  }

  // Unaligned core parity bits — identical scalar path in both encoders
  void getCoreParityBitsUnaligned(ocudu::lsb_bit_buffer_view& inputVec, const std::vector<ZDataType>* inputVecSplit)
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

        m_tmp[cn].circshift_accu_leq64(rotate, (*inputVecSplit)[col], data, m_zMask);
      }
      m_tmp[cn].store64(data, m_zMask);
    }

    // Inner Inverse Encoding — dispatch to the unaligned free function
    derived().template dispatchInnerInv<true>(m_tmp, m_parity_inner, inputVec);
  }

  // Encode core for unaligned lift sizes — shared between both encoders
  void encodeCoreUnaligned(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output)
  {
    auto inputDataSplitted = splitDataIntoLiftSizeParts(inputData, m_Zc);
    getCoreParityBitsUnaligned(inputData, &inputDataSplitted);

    const auto puncturedBits = ocudu::ldpc::bg_punctured_nodes * m_Zc;
    const auto systematicBits = inputData.size() - puncturedBits;
    const auto parityBits     = static_cast<uint32_t>(m_parity_inner.size()) * m_Zc;
    output.zero(systematicBits + parityBits);
    output.append_bits(inputData.data(), inputData.size() - puncturedBits, puncturedBits);
    for (const auto& segment : m_parity_inner) {
      const uint8_t* bytes = reinterpret_cast<const uint8_t*>(segment.m_data);
      output.append_bits(bytes, segment.m_Z_numOfBits);
    }

    m_unalignedDataAndCoreBits.clear();
    m_unalignedDataAndCoreBits.reserve(inputDataSplitted.size() + m_parity_inner.size());
    m_unalignedDataAndCoreBits.insert(m_unalignedDataAndCoreBits.end(),
                                      std::make_move_iterator(inputDataSplitted.begin()),
                                      std::make_move_iterator(inputDataSplitted.end()));
    m_unalignedDataAndCoreBits.insert(m_unalignedDataAndCoreBits.end(), m_parity_inner.begin(), m_parity_inner.end());
  }

  // Compute unaligned extension nodes — shared between both encoders
  void computeExtensionNodesUnaligned(ocudu::lsb_bit_buffer_view& dest,
                                      uint32_t          startNodeIdx,
                                      uint32_t          bitInFirst,
                                      uint32_t          totalBits) const
  {
    const auto Zc        = m_Zc;
    const auto nodeCount = (totalBits + bitInFirst + Zc - 1) / Zc;

    auto remaining = totalBits;
    auto bitOff    = bitInFirst;

    for (auto i = 0u; i != nodeCount; ++i, bitOff = 0) {
      const auto nodeIdx = startNodeIdx + i;
      const auto m       = ocudu::ldpc::bg_hr_parity_nodes + nodeIdx;
      const auto& row    = m_current_graph->get_adjacency_row(m);

      ZDataType scratch;
      scratch.setZSize(Zc);
      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        scratch.circshift_accu_leq64(rotate, m_unalignedDataAndCoreBits[col], data, m_zMask);
      }

      for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
        const uint16_t col    = static_cast<uint16_t>(Kbase() + k);
        const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          continue;
        }
        scratch.circshift_accu_leq64(rotate, m_unalignedDataAndCoreBits[col], data, m_zMask);
      }

      scratch.store64(data, m_zMask);

      alignas(64) uint8_t nodeBuf[64];
      std::memcpy(nodeBuf, reinterpret_cast<const uint8_t*>(scratch.m_data), (Zc + 7) / 8);

      uint32_t count = std::min(remaining, Zc - bitOff);
      dest.append_bits(nodeBuf, count, bitOff);
      remaining -= count;
    }
  }

  // Write codeblock — unaligned path shared between both encoders
  void writeCodeblockUnaligned(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const
  {
    const auto coreEnd = derived().getCoreRegionBits();

    if (offset < coreEnd) {
      auto coreBits = std::min(numBits, coreEnd - offset);
      dest.append_bits(m_coreOutput, coreBits, offset);
      if (coreBits == numBits)
        return;
      offset = coreEnd;
      numBits -= coreBits;
    }

    const uint32_t Zc        = m_Zc;
    const uint32_t extOffset = offset - coreEnd;
    computeExtensionNodesUnaligned(dest, extOffset / Zc, extOffset % Zc, numBits);
  }

public:
  uint32_t getCoreRegionBits() const override
  {
    return (Kbase() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes) *
           m_Zc;
  }
};
} // namespace ocudu::ldpc::packed
