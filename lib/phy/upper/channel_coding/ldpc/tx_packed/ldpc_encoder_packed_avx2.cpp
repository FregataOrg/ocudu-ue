// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed avx2 definitions.

#include "ldpc_encoder_packed_avx2.h"
// Supported by PU:
// SSE2, SSE3, SSE4.1, SSE4.2, SSE4A, AVX, AVX2
#include "ldpc_z_data_packed_avx2.h"
#include <cstring>
#include <immintrin.h>

namespace ldpcrt {
// encoding function for byte-aligned lift sizes (common case)
template <ldpcrt::LiftSizeAlignment mode>
void ldpc_encoder_packed_avx2::getCoreParityBitsGeneric(ldpc_packed_bits& inputVec)
{
  for (uint32_t cn = 0; cn < ldpc_parameters::BASE_CORE_PARITY_BITS; cn++) {
    const auto& row = m_current_graph->get_adjacency_row(cn);

    static constexpr bool isGt256 = (mode == BYTE_ALIGNED_GT_256);
    __m256i dataSimdLow  = _mm256_setzero_si256();
    __m256i dataSimdHigh = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate     = m_current_graph->get_lifted_node(cn, col);
      const auto     byteOffset = m_per_col_byte_offset[col];
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      if constexpr (isGt256)
        LdpcCircShift::circshift_accu_gt256_twin(rotate, m_twin_aligned_data, byteOffset, dataSimdLow, dataSimdHigh);
      else
        LdpcCircShift::circshift_accu_leq256_twin(rotate, m_twin_aligned_data, byteOffset, dataSimdLow, m_zMask);
    }
    // store the result(s)
    if constexpr (isGt256)
      m_tmp[cn].store_simd(dataSimdLow, dataSimdHigh);
    else
      m_tmp[cn].store_simd(dataSimdLow);
  }

  // Inner Inverse Encoding
  constexpr LiftSizeAlignment innerAlignment = mode;
  switch (m_encodeOptionInnerInverse) {
    case BG1_ILS_EQ_6:
      encodeInnerInv<BG1_ILS_EQ_6, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case BG1_ILS_NEQ_6:
      encodeInnerInv<BG1_ILS_NEQ_6, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case BG2_ILS_EQ_3_7:
      encodeInnerInv<BG2_ILS_EQ_3_7, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
    case BG2_ILS_NEQ_3_7:
      encodeInnerInv<BG2_ILS_NEQ_3_7, innerAlignment>(m_tmp, m_parity_inner, inputVec);
      break;
  }
}

// Unified inner inverse encoding for both GT_256 (2 AVX2 registers) and LEQ_256 (1 AVX2 register) alignments.
// XOR logic is identical for both; only the circshift and store operations differ by alignment.
// For LEQ_256, the _high registers are initialized to zero and their computations are optimized away by the compiler.
template <ldpcrt::EncodeOptionInnerInverse option, ldpcrt::LiftSizeAlignment alignment>
void encodeInnerInvCase(const std::vector<LdpcZData>&  input_vec,
                        std::vector<LdpcZData>&        output,
                        const ldpc_encoder_parameters& param,
                        ldpc_packed_bits&              input_stream,
                        const ZMask&                   zMask)
{
  if constexpr (alignment == UNALIGNED) {
    // Scalar uint64_t path for unaligned lift sizes (Z <= 64)
    uint64_t data0 = *reinterpret_cast<const uint64_t*>(input_vec[0].m_data) & zMask.low64;
    uint64_t data1 = *reinterpret_cast<const uint64_t*>(input_vec[1].m_data) & zMask.low64;
    uint64_t data2 = *reinterpret_cast<const uint64_t*>(input_vec[2].m_data) & zMask.low64;
    uint64_t data3 = *reinterpret_cast<const uint64_t*>(input_vec[3].m_data) & zMask.low64;

    if constexpr (option == BG1_ILS_EQ_6) {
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
    } else if constexpr (option == BG1_ILS_NEQ_6) {
      data1 = data0 ^ data1 ^ data2 ^ data3;
      output[0].store64(data1, zMask);

      output[1].circshift_leq64(1, data1, zMask);

      data3 = data1 ^ data3;
      output[3].store64(data3, zMask);

      data1 = data1 ^ data0;
      output[1].store64(data1, zMask);

      uint64_t out2 = data3 ^ data2;
      output[2].store64(out2, zMask);
    } else if constexpr (option == BG2_ILS_EQ_3_7) {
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
    } else if constexpr (option == BG2_ILS_NEQ_3_7) {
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
    // SIMD path for byte-aligned lift sizes (LEQ_256 and GT_256)
    static constexpr bool          isGt256             = (alignment == BYTE_ALIGNED_GT_256);
    static constexpr auto          AVX2_REGISTER_BYTES = 32;
    [[maybe_unused]] const __m128i store_mask          = _mm256_castsi256_si128(zMask.high);

    // load data (low registers always, high registers only for GT_256)
    __m256i data0_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[0].m_data));
    __m256i data1_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[1].m_data));
    __m256i data2_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[2].m_data));
    __m256i data3_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[3].m_data));
    __m256i data0_high = _mm256_setzero_si256();
    __m256i data1_high = _mm256_setzero_si256();
    __m256i data2_high = _mm256_setzero_si256();
    __m256i data3_high = _mm256_setzero_si256();
    if constexpr (isGt256) {
      data0_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[0].m_data + AVX2_REGISTER_BYTES));
      data1_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[1].m_data + AVX2_REGISTER_BYTES));
      data2_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[2].m_data + AVX2_REGISTER_BYTES));
      data3_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[3].m_data + AVX2_REGISTER_BYTES));
    }

    uint32_t const stride    = param.m_Zc_liftSize / 8;
    uint32_t       base_addr = stride * param.Kbase();

    // Store parity result at output index (0-3), dispatching to GT_256 or LEQ_256 path
    auto storeParity = [&](uint32_t idx, __m256i low, __m256i high) {
      if constexpr (isGt256)
        input_stream.storeSimdData384(base_addr + idx * stride, low, high, store_mask);
      else
        input_stream.storeSimdData256(base_addr + idx * stride, low, zMask.low, stride);
    };

    auto circshift = [&](uint16_t rotation, __m256i& low, __m256i& high) {
      if constexpr (isGt256)
        LdpcCircShift::circshift_gt256_twin(rotation, low, high, store_mask, param.m_Zc_liftSize / 8);
      else
        LdpcCircShift::circshift_leq256_twin(rotation, low, zMask, param.m_Zc_liftSize / 8);
    };

    if constexpr (option == BG1_ILS_EQ_6) {
      __m256i res0_low  = _mm256_xor_si256(data0_low, data1_low);
      res0_low          = _mm256_xor_si256(res0_low, data2_low);
      res0_low          = _mm256_xor_si256(res0_low, data3_low);
      __m256i res0_high = _mm256_xor_si256(data0_high, data1_high);
      res0_high         = _mm256_xor_si256(res0_high, data2_high);
      res0_high         = _mm256_xor_si256(res0_high, data3_high);
      uint16_t rotation = param.m_Zc_liftSize - 105 % param.m_Zc_liftSize;
      circshift(rotation, res0_low, res0_high);
      storeParity(0, res0_low, res0_high);

      data1_low  = _mm256_xor_si256(res0_low, data0_low);
      data1_high = _mm256_xor_si256(res0_high, data0_high);
      storeParity(1, data1_low, data1_high);

      data3_low  = _mm256_xor_si256(res0_low, data3_low);
      data3_high = _mm256_xor_si256(res0_high, data3_high);
      storeParity(3, data3_low, data3_high);

      data2_low  = _mm256_xor_si256(data3_low, data2_low);
      data2_high = _mm256_xor_si256(data3_high, data2_high);
      storeParity(2, data2_low, data2_high);
    } else if constexpr (option == BG1_ILS_NEQ_6) {
      data1_low  = _mm256_xor_si256(data0_low, data1_low);
      data1_low  = _mm256_xor_si256(data1_low, data2_low);
      data1_low  = _mm256_xor_si256(data1_low, data3_low);
      data1_high = _mm256_xor_si256(data0_high, data1_high);
      data1_high = _mm256_xor_si256(data1_high, data2_high);
      data1_high = _mm256_xor_si256(data1_high, data3_high);

      storeParity(0, data1_low, data1_high);
      circshift(1, data1_low, data1_high);

      data3_low  = _mm256_xor_si256(data1_low, data3_low);
      data3_high = _mm256_xor_si256(data1_high, data3_high);
      storeParity(3, data3_low, data3_high);

      data1_low  = _mm256_xor_si256(data1_low, data0_low);
      data1_high = _mm256_xor_si256(data1_high, data0_high);
      storeParity(1, data1_low, data1_high);

      __m256i out2_low  = _mm256_xor_si256(data3_low, data2_low);
      __m256i out2_high = _mm256_xor_si256(data3_high, data2_high);
      storeParity(2, out2_low, out2_high);
    } else if constexpr (option == BG2_ILS_EQ_3_7) {
      __m256i res0_low  = _mm256_xor_si256(data0_low, data2_low);
      res0_low          = _mm256_xor_si256(data1_low, res0_low);
      res0_low          = _mm256_xor_si256(res0_low, data3_low);
      __m256i res0_high = _mm256_xor_si256(data0_high, data2_high);
      res0_high         = _mm256_xor_si256(data1_high, res0_high);
      res0_high         = _mm256_xor_si256(res0_high, data3_high);

      storeParity(0, res0_low, res0_high);
      circshift(1, res0_low, res0_high);

      __m256i res1_low  = _mm256_xor_si256(data0_low, res0_low);
      __m256i res1_high = _mm256_xor_si256(data0_high, res0_high);
      storeParity(1, res1_low, res1_high);

      data2_low  = _mm256_xor_si256(res1_low, data1_low);
      data2_high = _mm256_xor_si256(res1_high, data1_high);
      storeParity(2, data2_low, data2_high);

      data3_low  = _mm256_xor_si256(res0_low, data3_low);
      data3_high = _mm256_xor_si256(res0_high, data3_high);
      storeParity(3, data3_low, data3_high);
    } else if constexpr (option == BG2_ILS_NEQ_3_7) {
      uint16_t rotation = param.m_Zc_liftSize - 1;
      data2_low         = _mm256_xor_si256(data0_low, data2_low);
      data2_low         = _mm256_xor_si256(data1_low, data2_low);
      data2_low         = _mm256_xor_si256(data2_low, data3_low);
      data2_high        = _mm256_xor_si256(data0_high, data2_high);
      data2_high        = _mm256_xor_si256(data1_high, data2_high);
      data2_high        = _mm256_xor_si256(data2_high, data3_high);

      circshift(rotation, data2_low, data2_high);
      storeParity(0, data2_low, data2_high);

      __m256i data_low  = _mm256_xor_si256(data2_low, data0_low);
      __m256i data_high = _mm256_xor_si256(data2_high, data0_high);
      storeParity(1, data_low, data_high);

      data_low  = _mm256_xor_si256(data_low, data1_low);
      data_high = _mm256_xor_si256(data_high, data1_high);
      storeParity(2, data_low, data_high);

      data3_low  = _mm256_xor_si256(data2_low, data3_low);
      data3_high = _mm256_xor_si256(data2_high, data3_high);
      storeParity(3, data3_low, data3_high);
    }
    input_stream.setNumOfBits((param.Kbase() + ldpc_parameters::BASE_CORE_PARITY_BITS) * param.m_Zc_liftSize);
  } // end else (SIMD path)
}

template <LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::encodeCore(ldpc_packed_bits& inputData, ldpc_packed_bits& output)
{
  // Prepare twin-aligned data for systematic bits
  m_twin_aligned_data.setNumOfBits(0);
  for (uint32_t col = 0; col < m_encParams.Kbase(); ++col) {
    m_twin_aligned_data.attachBitsAligned(inputData.getDataPtr() + m_per_col_byte_offset[col],
                                          m_encParams.m_Zc_liftSize);
    m_twin_aligned_data.attachBitsAligned(inputData.getDataPtr() + m_per_col_byte_offset[col],
                                          m_encParams.m_Zc_liftSize);
  }

  // Calculate and append core parity bits to inputData
  if constexpr (alignment == BYTE_ALIGNED_GT_256)
    getCoreParityBitsGeneric<BYTE_ALIGNED_GT_256>(inputData);
  else
    getCoreParityBitsGeneric<BYTE_ALIGNED_LEQ_256>(inputData);

  // Build output: systematic bits (after 2*Zc punctured) + core parity
  const auto puncturedBits = ldpc_parameters::PUNCTURED_BASE_BITS * m_encParams.m_Zc_liftSize;
  output.setNumOfBits(0);
  output.attachBitsAligned(inputData.getDataPtr(), inputData.getNumOfBits() - puncturedBits, puncturedBits);
}

// Explicit template instantiations
template void ldpc_encoder_packed_avx2::encodeCore<BYTE_ALIGNED_GT_256>(ldpc_packed_bits&, ldpc_packed_bits&);
template void ldpc_encoder_packed_avx2::encodeCore<BYTE_ALIGNED_LEQ_256>(ldpc_packed_bits&, ldpc_packed_bits&);

void ldpc_encoder_packed_avx2::encodeCodeBlockCore(const ldpc_encoder_parameters& encParams,
                                                   ldpc_packed_bits&              codeBlock)
{
  init(encParams);
  if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_GT_256, 1)) {
    encodeCore<BYTE_ALIGNED_GT_256>(codeBlock, m_coreOutput);
  } else if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_LEQ_256, 1)) {
    encodeCore<BYTE_ALIGNED_LEQ_256>(codeBlock, m_coreOutput);
  } else {
    encodeCoreUnaligned(codeBlock, m_coreOutput);
  }
}

// Compute consecutive extension nodes and append to dest (SIMD paths only).
template <ldpcrt::LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::computeExtensionNodes(ldpc_packed_bits& dest,
                                                     uint32_t          startNodeIdx,
                                                     uint32_t          bitInFirst,
                                                     uint32_t          totalBits) const
{
  const auto Zc         = m_encParams.m_Zc_liftSize;
  const auto bytesPerZc = Zc / 8;
  const auto nodeCount  = (totalBits + bitInFirst + Zc - 1) / Zc;

  static constexpr bool          isGt256    = (alignment == BYTE_ALIGNED_GT_256);
  [[maybe_unused]] const __m128i store_mask = _mm256_castsi256_si128(m_zMask.high);

  auto byteOffset = 0u;
  for (auto i = 0u; i < nodeCount; ++i, byteOffset += bytesPerZc) {
    const auto nodeIdx = startNodeIdx + i;
    const auto m       = ldpc_parameters::BASE_CORE_PARITY_BITS + nodeIdx;
    const auto& row    = m_current_graph->get_adjacency_row(m);

    __m256i dataSimdLow  = _mm256_setzero_si256();
    __m256i dataSimdHigh = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= m_encParams.Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      if constexpr (isGt256)
        LdpcCircShift::circshift_accu_gt256_twin(
            rotate, m_twin_aligned_data, m_per_col_byte_offset[col], dataSimdLow, dataSimdHigh);
      else
        LdpcCircShift::circshift_accu_leq256_twin(
            rotate, m_twin_aligned_data, m_per_col_byte_offset[col], dataSimdLow, m_zMask);
    }

    for (uint32_t k = 0; k < ldpc_parameters::BASE_CORE_PARITY_BITS; ++k) {
      const uint16_t col    = static_cast<uint16_t>(m_encParams.Kbase() + k);
      const uint16_t rotate = m_current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        continue;
      }

      if constexpr (isGt256)
        LdpcCircShift::circshift_accu_gt256_twin(
            rotate, m_twin_aligned_data, m_per_col_byte_offset[col], dataSimdLow, dataSimdHigh);
      else
        LdpcCircShift::circshift_accu_leq256_twin(
            rotate, m_twin_aligned_data, m_per_col_byte_offset[col], dataSimdLow, m_zMask);
    }
    if constexpr (isGt256)
      m_extensionBuf.storeSimdData384(byteOffset, dataSimdLow, dataSimdHigh, store_mask);
    else
      m_extensionBuf.storeSimdData256(byteOffset, dataSimdLow, m_zMask.low, bytesPerZc);
  }

  dest.attachBits(m_extensionBuf.getDataPtr(), totalBits, bitInFirst, 0);
}

// Template version of writeCodeblockImpl dispatched by alignment (aligned paths only)
template <ldpcrt::LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::writeCodeblockImpl(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const
{
  const auto coreEnd = getCoreRegionBits();

  // 1) Copy core-region portion (if any)
  if (offset < coreEnd) {
    auto coreBits = std::min(numBits, coreEnd - offset);
    dest.attachBits(m_coreOutput, coreBits, offset, 0);
    if (coreBits == numBits)
      return;
    offset = coreEnd;
    numBits -= coreBits;
  }

  // 2) Extension region: append core parity columns to twin-aligned data on-demand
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

void ldpc_encoder_packed_avx2::writeCodeblock(ldpc_packed_bits& dest, uint32_t offset, uint32_t numBits) const
{
  if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_GT_256, 1))
    writeCodeblockImpl<BYTE_ALIGNED_GT_256>(dest, offset, numBits);
  else if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_LEQ_256, 1))
    writeCodeblockImpl<BYTE_ALIGNED_LEQ_256>(dest, offset, numBits);
  else
    writeCodeblockUnaligned(dest, offset, numBits);
}

// Explicit template instantiations for writeCodeblockImpl
template void
ldpc_encoder_packed_avx2::writeCodeblockImpl<BYTE_ALIGNED_GT_256>(ldpc_packed_bits&, uint32_t, uint32_t) const;
template void
ldpc_encoder_packed_avx2::writeCodeblockImpl<BYTE_ALIGNED_LEQ_256>(ldpc_packed_bits&, uint32_t, uint32_t) const;

} // namespace ldpcrt
