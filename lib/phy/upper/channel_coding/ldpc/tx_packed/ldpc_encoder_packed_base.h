// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed base declarations.

#pragma once

#include "../ldpc_graph_impl.h"
#include "../ldpc_luts_impl.h"
#include "ldpc_packed_bits.h"
#include "ldpc_parameters.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include <algorithm>
#include <cassert>
#include <cstring>
#include <iterator>
#include <vector>

namespace ldpcrt {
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

  // ---- shared member data ----
  InnerInvEnum            m_encodeOptionInnerInverse;
  AlignmentEnum           m_liftSizeAlignment;
  ZMaskType               m_zMask;
  ldpc_encoder_parameters         m_encParams;
  const ocudu::ldpc_graph_impl* m_current_graph = nullptr;

  std::vector<ZDataType>   m_tmp{ldpc_parameters::BASE_CORE_PARITY_BITS};
  std::vector<ZDataType>   m_parity_inner{ldpc_parameters::BASE_CORE_PARITY_BITS};
  ldpc_packed_bits         m_coreOutput{ldpc_parameters::MAX_ENC_CB_BUFFER_SIZE};
  mutable ldpc_packed_bits m_extensionBuf{ldpc_parameters::MAX_ENC_CB_BUFFER_SIZE};
  mutable ldpc_packed_bits m_twin_aligned_data{
      (ldpc_parameters::MAX_CB_BUFFER_SIZE + ldpc_parameters::BASE_CORE_PARITY_BITS) * 2};
  std::vector<ZDataType> m_unalignedDataAndCoreBits;
  uint32_t m_per_col_byte_offset[ldpc_parameters::BASE_CORE_INFO_BITS[0] + ldpc_parameters::BASE_CORE_PARITY_BITS] = {
      0};

  // ---- helpers ----
  Derived&       derived() { return static_cast<Derived&>(*this); }
  const Derived& derived() const { return static_cast<const Derived&>(*this); }

  // ---- shared implementations ----

  void initBuffers()
  {
    for (auto& entry : m_tmp)
      entry.setZSize(m_encParams.m_Zc_liftSize);
    for (auto& entry : m_parity_inner)
      entry.setZSize(m_encParams.m_Zc_liftSize);
  }

  void init(const ldpc_encoder_parameters& encParams)
  {
    m_encParams = encParams;
    initBuffers();
    m_liftSizeAlignment = derived().classifyAlignment(m_encParams.m_Zc_liftSize);
    uint32_t bytesPerZc = m_encParams.m_Zc_liftSize / 8;
    for (uint32_t col = 0; col < ldpc_parameters::BASE_CORE_INFO_BITS[0] + ldpc_parameters::BASE_CORE_PARITY_BITS;
         col++)
      m_per_col_byte_offset[col] = col * bytesPerZc;

    m_encodeOptionInnerInverse =
        (m_encParams.m_numBaseGraph == 1)
            ? ((m_encParams.m_iLS == 6) ? Derived::INV_BG1_ILS_EQ_6 : Derived::INV_BG1_ILS_NEQ_6)
            : (((m_encParams.m_iLS == 3) | (m_encParams.m_iLS == 7)) ? Derived::INV_BG2_ILS_EQ_3_7
                                                                     : Derived::INV_BG2_ILS_NEQ_3_7);
    const auto bg = (m_encParams.m_numBaseGraph == 1) ? ocudu::ldpc_base_graph_type::BG1
                                                      : ocudu::ldpc_base_graph_type::BG2;
    const auto ls = static_cast<ocudu::ldpc::lifting_size_t>(m_encParams.m_Zc_liftSize);
    const uint8_t pos  = ocudu::ldpc::get_lifting_size_position(ls);
    const unsigned skip = (bg == ocudu::ldpc_base_graph_type::BG2) ? ocudu::ldpc::NOF_LIFTING_SIZES : 0;
    m_current_graph     = &ocudu::ldpc::graph_array[skip + pos];
    m_zMask             = ZMaskType::fromZSize(m_encParams.m_Zc_liftSize);
  }

  static std::vector<ZDataType> splitDataIntoLiftSizeParts(const ldpc_packed_bits& inputData, uint16_t liftSizeBits)
  {
    const auto             inputSizeBits = inputData.getNumOfBits();
    const auto             numOfElements = inputSizeBits / liftSizeBits;
    std::vector<ZDataType> output{numOfElements};

    const uint8_t  relevantBitsHighZdim = liftSizeBits % 8;
    const uint16_t byteIdxHighZdim      = (liftSizeBits - relevantBitsHighZdim) / 8;
    const auto     maskHighZdim         = static_cast<uint8_t>((1 << relevantBitsHighZdim) - 1);

    for (uint32_t frameIdx = 0; frameIdx < numOfElements; frameIdx++) {
      output[frameIdx].setZSize(liftSizeBits);
      const auto bitIdxSrc       = liftSizeBits * frameIdx;
      const auto byteIdxStartSrc = static_cast<uint32_t>(bitIdxSrc / 8);
      const auto byteIdxEndSrc   = static_cast<uint32_t>((bitIdxSrc + liftSizeBits + 7) / 8);
      uint8_t*   destBytes       = reinterpret_cast<uint8_t*>(output[frameIdx].m_data);
      std::copy(&inputData.getDataPtr()[byteIdxStartSrc], &inputData.getDataPtr()[byteIdxEndSrc], destBytes);

      const uint8_t bitsToClearLow = bitIdxSrc % 8;
      output[frameIdx].shiftRight(bitsToClearLow);
      destBytes[byteIdxHighZdim] = destBytes[byteIdxHighZdim] & maskHighZdim;
    }
    return output;
  }

  // Unaligned core parity bits — identical scalar path in both encoders
  void getCoreParityBitsUnaligned(ldpc_packed_bits& inputVec, const std::vector<ZDataType>* inputVecSplit)
  {
    for (uint32_t cn = 0; cn < ldpc_parameters::BASE_CORE_PARITY_BITS; cn++) {
      const auto& row = m_current_graph->get_adjacency_row(cn);

      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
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
  void encodeCoreUnaligned(ldpc_packed_bits& inputData, ldpc_packed_bits& output)
  {
    auto inputDataSplitted = splitDataIntoLiftSizeParts(inputData, m_encParams.m_Zc_liftSize);
    getCoreParityBitsUnaligned(inputData, &inputDataSplitted);

    const auto puncturedBits = ldpc_parameters::PUNCTURED_BASE_BITS * m_encParams.m_Zc_liftSize;
    output.reset();
    output.attachBits(inputData.getDataPtr(), inputData.getNumOfBits() - puncturedBits, puncturedBits);
    for (const auto& segment : m_parity_inner) {
      const uint8_t* bytes = reinterpret_cast<const uint8_t*>(segment.m_data);
      output.attachBits(bytes, segment.m_Z_numOfBits);
    }

    m_unalignedDataAndCoreBits.clear();
    m_unalignedDataAndCoreBits.reserve(inputDataSplitted.size() + m_parity_inner.size());
    m_unalignedDataAndCoreBits.insert(m_unalignedDataAndCoreBits.end(),
                                      std::make_move_iterator(inputDataSplitted.begin()),
                                      std::make_move_iterator(inputDataSplitted.end()));
    m_unalignedDataAndCoreBits.insert(m_unalignedDataAndCoreBits.end(), m_parity_inner.begin(), m_parity_inner.end());
  }

  // Compute unaligned extension nodes — shared between both encoders
  void computeExtensionNodesUnaligned(ldpc_packed_bits& dest,
                                      uint32_t          startNodeIdx,
                                      uint32_t          bitInFirst,
                                      uint32_t          totalBits) const
  {
    const auto Zc        = m_encParams.m_Zc_liftSize;
    const auto nodeCount = (totalBits + bitInFirst + Zc - 1) / Zc;

    auto remaining = totalBits;
    auto bitOff    = bitInFirst;

    for (auto i = 0u; i < nodeCount; ++i, bitOff = 0) {
      const auto nodeIdx = startNodeIdx + i;
      const auto m       = ldpc_parameters::BASE_CORE_PARITY_BITS + nodeIdx;
      const auto& row    = m_current_graph->get_adjacency_row(m);

      ZDataType scratch;
      scratch.setZSize(Zc);
      uint64_t data = 0;
      for (uint16_t col : row) {
        if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
          break;
        }

        const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
        if (rotate == ocudu::ldpc::NO_EDGE) {
          break;
        }

        scratch.circshift_accu_leq64(rotate, m_unalignedDataAndCoreBits[col], data, m_zMask);
      }

      for (uint32_t k = 0; k < ldpc_parameters::BASE_CORE_PARITY_BITS; ++k) {
        const uint16_t col    = static_cast<uint16_t>(m_encParams.Kbase() + k);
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
      dest.attachBits(nodeBuf, count, bitOff, 0);
      remaining -= count;
    }
  }

  // Write codeblock — unaligned path shared between both encoders
  void writeCodeblockUnaligned(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const
  {
    const auto coreEnd = derived().getCoreRegionBits();

    if (offset < coreEnd) {
      auto coreBits = std::min(numBits, coreEnd - offset);
      dest.attachBits(m_coreOutput, coreBits, offset, 0);
      if (coreBits == numBits)
        return;
      offset = coreEnd;
      numBits -= coreBits;
    }

    const uint32_t Zc        = m_encParams.m_Zc_liftSize;
    const uint32_t extOffset = offset - coreEnd;
    computeExtensionNodesUnaligned(dest, extOffset / Zc, extOffset % Zc, numBits);
  }

public:
  uint32_t getCoreRegionBits() const override
  {
    return (m_encParams.Kbase() + ldpc_parameters::BASE_CORE_PARITY_BITS - ldpc_parameters::PUNCTURED_BASE_BITS) *
           m_encParams.m_Zc_liftSize;
  }
};
} // namespace ldpcrt
