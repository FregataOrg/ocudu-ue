// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed generic definitions.

#include "ldpc_encoder_packed_generic.h"
#include "ldpc_z_data_packed_generic.h"
#include <cassert>
#include <cstring>

namespace ldpcrt {
// Aligned-only core parity bits — uses uint64_t[6] scalar path
template <GenericLiftSizeAlignment mode>
void ldpc_encoder_packed_generic::getCoreParityBitsGeneric(ldpc_packed_bits& inputVec)
{
  for (uint32_t cn = 0; cn < ldpc_parameters::BASE_CORE_PARITY_BITS; cn++) {
    const auto& row = m_current_graph->get_adjacency_row(cn);

    uint64_t accum[GENERIC_Z_BLOCK_U64] = {0};
    for (uint16_t col : row) {
      if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = m_current_graph->get_lifted_node(cn, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, m_per_col_byte_offset[col], accum, m_zMask);
    }
    m_tmp[cn].store(accum);
  }

  // Inner Inverse Encoding
  constexpr GenericLiftSizeAlignment innerAlignment = mode;
  switch (m_encodeOptionInnerInverse) {
    case GENERIC_BG1_ILS_EQ_6:
      encodeInnerInv<GENERIC_BG1_ILS_EQ_6, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case GENERIC_BG1_ILS_NEQ_6:
      encodeInnerInv<GENERIC_BG1_ILS_NEQ_6, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case GENERIC_BG2_ILS_EQ_3_7:
      encodeInnerInv<GENERIC_BG2_ILS_EQ_3_7, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case GENERIC_BG2_ILS_NEQ_3_7:
      encodeInnerInv<GENERIC_BG2_ILS_NEQ_3_7, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
  }
}

// Helper: load uint64_t[6] from GenericZData, masked
static inline void loadMasked(const GenericZData& zd, const GenericZMask& mask, uint64_t out[GENERIC_Z_BLOCK_U64])
{
  for (uint32_t i = 0; i < GENERIC_Z_BLOCK_U64; ++i)
    out[i] = zd.m_data[i] & mask.mask[i];
}

// Helper: XOR two uint64_t[6] arrays
static inline void xor6(uint64_t a[GENERIC_Z_BLOCK_U64], const uint64_t b[GENERIC_Z_BLOCK_U64])
{
  for (uint32_t i = 0; i < GENERIC_Z_BLOCK_U64; ++i)
    a[i] ^= b[i];
}

// Helper: copy uint64_t[6]
static inline void copy6(uint64_t dst[GENERIC_Z_BLOCK_U64], const uint64_t src[GENERIC_Z_BLOCK_U64])
{
  std::memcpy(dst, src, GENERIC_Z_BLOCK_U64 * sizeof(uint64_t));
}

// Helper: store uint64_t[6] to ldpc_packed_bits at byte offset
static inline void storeToDataVector(ldpc_packed_bits& dv,
                                     uint32_t          byteOffset,
                                     const uint64_t    data[GENERIC_Z_BLOCK_U64],
                                     uint32_t          bytesPerZc)
{
  std::memcpy(dv.getDataPtr() + byteOffset, data, bytesPerZc);
}

template <GenericEncodeOptionInnerInverse option, GenericLiftSizeAlignment alignment>
void encodeInnerInvCase(const std::vector<GenericZData>& input_vec,
                        std::vector<GenericZData>&       output,
                        const ldpc_encoder_parameters&   param,
                        ldpc_packed_bits&                input_stream,
                        const GenericZMask&              zMask)
{
  if constexpr (alignment == GENERIC_UNALIGNED) {
    // Scalar uint64_t path
    uint64_t data0 = input_vec[0].m_data[0] & zMask.low64;
    uint64_t data1 = input_vec[1].m_data[0] & zMask.low64;
    uint64_t data2 = input_vec[2].m_data[0] & zMask.low64;
    uint64_t data3 = input_vec[3].m_data[0] & zMask.low64;

    if constexpr (option == GENERIC_BG1_ILS_EQ_6) {
      uint64_t res0     = data0 ^ data1 ^ data2 ^ data3;
      uint16_t rotation = param.m_Zc_liftSize - 105 % param.m_Zc_liftSize;
      output[0].circshift_leq64(rotation, res0, zMask);
      output[0].store64(res0, zMask);
      data1 = res0 ^ data0;
      output[1].store64(data1, zMask);
      data3 = res0 ^ data3;
      output[3].store64(data3, zMask);
      data2 = data3 ^ data2;
      output[2].store64(data2, zMask);
    } else if constexpr (option == GENERIC_BG1_ILS_NEQ_6) {
      data1 = data0 ^ data1 ^ data2 ^ data3;
      output[0].store64(data1, zMask);
      output[1].circshift_leq64(1, data1, zMask);
      data3 = data1 ^ data3;
      output[3].store64(data3, zMask);
      data1 = data1 ^ data0;
      output[1].store64(data1, zMask);
      uint64_t out2 = data3 ^ data2;
      output[2].store64(out2, zMask);
    } else if constexpr (option == GENERIC_BG2_ILS_EQ_3_7) {
      uint64_t res0 = data0 ^ data2;
      res0          = data1 ^ res0;
      res0          = res0 ^ data3;
      output[0].store64(res0, zMask);
      output[1].circshift_leq64(1, res0, zMask);
      uint64_t res1 = data0 ^ res0;
      output[1].store64(res1, zMask);
      data2 = res1 ^ data1;
      output[2].store64(data2, zMask);
      data3 = res0 ^ data3;
      output[3].store64(data3, zMask);
    } else if constexpr (option == GENERIC_BG2_ILS_NEQ_3_7) {
      uint16_t rotation = param.m_Zc_liftSize - 1;
      data2             = data0 ^ data2;
      data2             = data1 ^ data2;
      data2             = data2 ^ data3;
      output[0].circshift_leq64(rotation, data2, zMask);
      output[0].store64(data2, zMask);
      uint64_t data = data2 ^ data0;
      output[1].store64(data, zMask);
      data = data ^ data1;
      output[2].store64(data, zMask);
      data3 = data2 ^ data3;
      output[3].store64(data3, zMask);
    }
  } else {
    // Generic aligned path using uint64_t[6]
    uint32_t const stride    = param.m_Zc_liftSize / 8;
    uint32_t       base_addr = stride * param.Kbase();

    uint64_t d0[GENERIC_Z_BLOCK_U64], d1[GENERIC_Z_BLOCK_U64], d2[GENERIC_Z_BLOCK_U64], d3[GENERIC_Z_BLOCK_U64];
    loadMasked(input_vec[0], zMask, d0);
    loadMasked(input_vec[1], zMask, d1);
    loadMasked(input_vec[2], zMask, d2);
    loadMasked(input_vec[3], zMask, d3);

    auto storeResult = [&](uint32_t idx, uint64_t data[GENERIC_Z_BLOCK_U64]) {
      storeToDataVector(input_stream, base_addr + idx * stride, data, stride);
    };

    if constexpr (option == GENERIC_BG1_ILS_EQ_6) {
      uint64_t res0[GENERIC_Z_BLOCK_U64];
      copy6(res0, d0);
      xor6(res0, d1);
      xor6(res0, d2);
      xor6(res0, d3);
      uint16_t rotation = param.m_Zc_liftSize - 105 % param.m_Zc_liftSize;
      GenericCircShift::circshift_aligned_twin(rotation, res0, zMask, stride);
      storeResult(0, res0);

      xor6(d0, res0);
      storeResult(1, d0);

      xor6(d3, res0);
      storeResult(3, d3);

      xor6(d2, d3);
      storeResult(2, d2);
    } else if constexpr (option == GENERIC_BG1_ILS_NEQ_6) {
      xor6(d1, d0);
      xor6(d1, d2);
      xor6(d1, d3);
      storeResult(0, d1);

      uint64_t shifted[GENERIC_Z_BLOCK_U64];
      copy6(shifted, d1);
      GenericCircShift::circshift_aligned_twin(1, shifted, zMask, stride);

      xor6(d3, shifted);
      storeResult(3, d3);

      xor6(shifted, d0);
      storeResult(1, shifted);

      uint64_t out2[GENERIC_Z_BLOCK_U64];
      copy6(out2, d3);
      xor6(out2, d2);
      storeResult(2, out2);
    } else if constexpr (option == GENERIC_BG2_ILS_EQ_3_7) {
      uint64_t res0[GENERIC_Z_BLOCK_U64];
      copy6(res0, d0);
      xor6(res0, d2);
      xor6(res0, d1);
      xor6(res0, d3);
      storeResult(0, res0);

      uint64_t shifted[GENERIC_Z_BLOCK_U64];
      copy6(shifted, res0);
      GenericCircShift::circshift_aligned_twin(1, shifted, zMask, stride);

      uint64_t res1[GENERIC_Z_BLOCK_U64];
      copy6(res1, d0);
      xor6(res1, shifted);
      storeResult(1, res1);

      xor6(d1, res1);
      storeResult(2, d1);

      xor6(d3, shifted);
      storeResult(3, d3);
    } else if constexpr (option == GENERIC_BG2_ILS_NEQ_3_7) {
      xor6(d2, d0);
      xor6(d2, d1);
      xor6(d2, d3);
      uint16_t rotation = param.m_Zc_liftSize - 1;
      GenericCircShift::circshift_aligned_twin(rotation, d2, zMask, stride);
      storeResult(0, d2);

      uint64_t data[GENERIC_Z_BLOCK_U64];
      copy6(data, d2);
      xor6(data, d0);
      storeResult(1, data);

      xor6(data, d1);
      storeResult(2, data);

      xor6(d3, d2);
      storeResult(3, d3);
    }

    input_stream.setNumOfBits((param.Kbase() + ldpc_parameters::BASE_CORE_PARITY_BITS) * param.m_Zc_liftSize);
  }
}

// Explicit instantiations for encodeInnerInvCase
template void encodeInnerInvCase<GENERIC_BG1_ILS_EQ_6, GENERIC_UNALIGNED>(const std::vector<GenericZData>&,
                                                                          std::vector<GenericZData>&,
                                                                          const ldpc_encoder_parameters&,
                                                                          ldpc_packed_bits&,
                                                                          const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG1_ILS_NEQ_6, GENERIC_UNALIGNED>(const std::vector<GenericZData>&,
                                                                           std::vector<GenericZData>&,
                                                                           const ldpc_encoder_parameters&,
                                                                           ldpc_packed_bits&,
                                                                           const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG2_ILS_EQ_3_7, GENERIC_UNALIGNED>(const std::vector<GenericZData>&,
                                                                            std::vector<GenericZData>&,
                                                                            const ldpc_encoder_parameters&,
                                                                            ldpc_packed_bits&,
                                                                            const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG2_ILS_NEQ_3_7, GENERIC_UNALIGNED>(const std::vector<GenericZData>&,
                                                                             std::vector<GenericZData>&,
                                                                             const ldpc_encoder_parameters&,
                                                                             ldpc_packed_bits&,
                                                                             const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG1_ILS_EQ_6, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                                        std::vector<GenericZData>&,
                                                                        const ldpc_encoder_parameters&,
                                                                        ldpc_packed_bits&,
                                                                        const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG1_ILS_NEQ_6, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                                         std::vector<GenericZData>&,
                                                                         const ldpc_encoder_parameters&,
                                                                         ldpc_packed_bits&,
                                                                         const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG2_ILS_EQ_3_7, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                                          std::vector<GenericZData>&,
                                                                          const ldpc_encoder_parameters&,
                                                                          ldpc_packed_bits&,
                                                                          const GenericZMask&);
template void encodeInnerInvCase<GENERIC_BG2_ILS_NEQ_3_7, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                                           std::vector<GenericZData>&,
                                                                           const ldpc_encoder_parameters&,
                                                                           ldpc_packed_bits&,
                                                                           const GenericZMask&);

template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::encodeCore(ldpc_packed_bits& inputData, ldpc_packed_bits& output)
{
  // Prepare twin-aligned data for systematic bits
  m_twin_aligned_data.setNumOfBits(0);
  for (uint32_t col = 0; col < m_encParams.Kbase(); ++col) {
    m_twin_aligned_data.attachBitsAligned(inputData.getDataPtr() + m_per_col_byte_offset[col],
                                          m_encParams.m_Zc_liftSize);
    m_twin_aligned_data.attachBitsAligned(inputData.getDataPtr() + m_per_col_byte_offset[col],
                                          m_encParams.m_Zc_liftSize);
  }

  getCoreParityBitsGeneric<GENERIC_ALIGNED>(inputData);

  const auto puncturedBits = ldpc_parameters::PUNCTURED_BASE_BITS * m_encParams.m_Zc_liftSize;
  output.setNumOfBits(0);
  output.attachBitsAligned(inputData.getDataPtr(), inputData.getNumOfBits() - puncturedBits, puncturedBits);
}

template void ldpc_encoder_packed_generic::encodeCore<GENERIC_ALIGNED>(ldpc_packed_bits&, ldpc_packed_bits&);

void ldpc_encoder_packed_generic::encodeCodeBlockCore(const ldpc_encoder_parameters& encParams,
                                                      ldpc_packed_bits&              codeBlock)
{
  init(encParams);
  if (m_liftSizeAlignment == GENERIC_ALIGNED)
    encodeCore<GENERIC_ALIGNED>(codeBlock, m_coreOutput);
  else
    encodeCoreUnaligned(codeBlock, m_coreOutput);
}

// Compute aligned extension nodes — uses uint64_t[6] scalar path
template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::computeExtensionNodes(ldpc_packed_bits& dest,
                                                        uint32_t          startNodeIdx,
                                                        uint32_t          bitInFirst,
                                                        uint32_t          totalBits) const
{
  const auto Zc         = m_encParams.m_Zc_liftSize;
  const auto bytesPerZc = Zc / 8;
  const auto nodeCount  = (totalBits + bitInFirst + Zc - 1) / Zc;

  auto byteOffset = 0u;
  for (auto i = 0u; i < nodeCount; ++i, byteOffset += bytesPerZc) {
    const auto nodeIdx = startNodeIdx + i;
    const auto m       = ldpc_parameters::BASE_CORE_PARITY_BITS + nodeIdx;
    const auto& row    = m_current_graph->get_adjacency_row(m);

    uint64_t accum[GENERIC_Z_BLOCK_U64] = {0};
    for (uint16_t col : row) {
      if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, m_per_col_byte_offset[col], accum, m_zMask);
    }

    for (uint32_t k = 0; k < ldpc_parameters::BASE_CORE_PARITY_BITS; ++k) {
      const uint16_t col    = static_cast<uint16_t>(m_encParams.Kbase() + k);
      const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        continue;
      }
      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, m_per_col_byte_offset[col], accum, m_zMask);
    }

    std::memcpy(m_extensionBuf.getDataPtr() + byteOffset, accum, bytesPerZc);
  }

  dest.attachBits(m_extensionBuf.getDataPtr(), totalBits, bitInFirst, 0);
}

// Aligned writeCodeblockImpl
template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::writeCodeblockImpl(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const
{
  const auto coreEnd = getCoreRegionBits();

  if (offset < coreEnd) {
    auto coreBits = std::min(numBits, coreEnd - offset);
    dest.attachBits(m_coreOutput, coreBits, offset, 0);
    if (coreBits == numBits)
      return;
    offset = coreEnd;
    numBits -= coreBits;
  }

  m_twin_aligned_data.setNumOfBits(m_encParams.K_lengthUncodedBits() * 2);
  for (uint32_t col = m_encParams.Kbase() - ldpc_parameters::PUNCTURED_BASE_BITS;
       col < m_encParams.Kbase() + ldpc_parameters::BASE_CORE_PARITY_BITS - ldpc_parameters::PUNCTURED_BASE_BITS;
       ++col) {
    const uint32_t coreOutputByteOffset = m_per_col_byte_offset[col];
    m_twin_aligned_data.attachBitsAligned(m_coreOutput.getDataPtr() + coreOutputByteOffset, m_encParams.m_Zc_liftSize);
    m_twin_aligned_data.attachBitsAligned(m_coreOutput.getDataPtr() + coreOutputByteOffset, m_encParams.m_Zc_liftSize);
  }

  const uint32_t Zc        = m_encParams.m_Zc_liftSize;
  const uint32_t extOffset = offset - coreEnd;

  computeExtensionNodes<alignment>(dest, extOffset / Zc, extOffset % Zc, numBits);
}

void ldpc_encoder_packed_generic::writeCodeblock(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const
{
  if (m_liftSizeAlignment == GENERIC_ALIGNED)
    writeCodeblockImpl<GENERIC_ALIGNED>(dest, offset, numBits);
  else
    writeCodeblockUnaligned(dest, offset, numBits);
}

template void
ldpc_encoder_packed_generic::writeCodeblockImpl<GENERIC_ALIGNED>(ldpc_packed_bits&, uint32_t, uint32_t) const;

} // namespace ldpcrt
