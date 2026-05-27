// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed avx2 definitions.

#include "ldpc_encoder_packed_avx2.h"
#include <algorithm>
#include <iterator>

namespace ocudu::ldpc::packed {
using namespace ldpc_z_data;

// ---- Methods moved from CRTP base ----

void ldpc_encoder_packed_avx2::init(const ocudu::ldpc_encoder::configuration& cfg)
{
  init_typed_state(cfg,
                   m_tmp,
                   m_parity_inner,
                   m_liftSizeAlignment,
                   m_encodeOptionInnerInverse,
                   m_zMask,
                   [this](uint16_t zc) { return classifyAlignment(zc); },
                   BG1_ILS_EQ_6,
                   BG1_ILS_NEQ_6,
                   BG2_ILS_EQ_3_7,
                   BG2_ILS_NEQ_3_7);
}

// ---- Byte-aligned encoding (common case) ----
template <LiftSizeAlignment mode>
void ldpc_encoder_packed_avx2::getCoreParityBitsGeneric(ocudu::lsb_bit_buffer_view& inputVec)
{
  for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
    const auto& row = m_current_graph->get_adjacency_row(cn);

    static constexpr bool isGt256 = (mode == BYTE_ALIGNED_GT_256);
    __m256i dataSimdLow  = _mm256_setzero_si256();
    __m256i dataSimdHigh = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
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
template <EncodeOptionInnerInverse option, LiftSizeAlignment alignment>
void encodeInnerInvCase(const std::vector<LdpcZData>&  input_vec,
                        std::vector<LdpcZData>&        output,
                        uint16_t Zc, uint32_t kbase_val,
                        ocudu::lsb_bit_buffer_view&              input_stream,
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
      uint16_t rotation = Zc - 105 % Zc;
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
      uint16_t rotation = Zc - 1;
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

    uint32_t const stride    = Zc / 8;
    uint32_t       base_addr = stride * kbase_val;

    // Store parity result at output index (0-3), dispatching to GT_256 or LEQ_256 path
    auto storeParity = [&](uint32_t idx, __m256i low, __m256i high) {
      if constexpr (isGt256)
        store_simd_data384(input_stream, base_addr + idx * stride, low, high, store_mask);
      else
        store_simd_data256(input_stream, base_addr + idx * stride, low, zMask.low, stride);
    };

    auto circshift = [&](uint16_t rotation, __m256i& low, __m256i& high) {
      if constexpr (isGt256)
        LdpcCircShift::circshift_gt256_twin(rotation, low, high, store_mask, Zc / 8);
      else
        LdpcCircShift::circshift_leq256_twin(rotation, low, zMask, Zc / 8);
    };

    if constexpr (option == BG1_ILS_EQ_6) {
      __m256i res0_low  = _mm256_xor_si256(data0_low, data1_low);
      res0_low          = _mm256_xor_si256(res0_low, data2_low);
      res0_low          = _mm256_xor_si256(res0_low, data3_low);
      __m256i res0_high = _mm256_xor_si256(data0_high, data1_high);
      res0_high         = _mm256_xor_si256(res0_high, data2_high);
      res0_high         = _mm256_xor_si256(res0_high, data3_high);
      uint16_t rotation = Zc - 105 % Zc;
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
      uint16_t rotation = Zc - 1;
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
    input_stream.resize((kbase_val + ocudu::ldpc::bg_hr_parity_nodes) * Zc);
  } // end else (SIMD path)
}

template <LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::encodeCore(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output)
{
  // Prepare twin-aligned data for systematic bits
  m_twin_aligned_data.resize(0);
  for (uint32_t col = 0; col != Kbase(); ++col) {
    m_twin_aligned_data.append_bits_aligned(inputData.data() + m_per_col_byte_offset[col],
                                          m_Zc);
    m_twin_aligned_data.append_bits_aligned(inputData.data() + m_per_col_byte_offset[col],
                                          m_Zc);
  }

  // Calculate and append core parity bits to inputData
  if constexpr (alignment == BYTE_ALIGNED_GT_256)
    getCoreParityBitsGeneric<BYTE_ALIGNED_GT_256>(inputData);
  else
    getCoreParityBitsGeneric<BYTE_ALIGNED_LEQ_256>(inputData);

  // Build output: systematic bits (after 2*Zc punctured) + core parity
  const auto puncturedBits = ocudu::ldpc::bg_punctured_nodes * m_Zc;
  output.resize(0);
  output.append_bits_aligned(inputData.data(), inputData.size() - puncturedBits, puncturedBits);
}

// Explicit template instantiations
template void ldpc_encoder_packed_avx2::encodeCore<BYTE_ALIGNED_GT_256>(ocudu::lsb_bit_buffer_view&, ocudu::lsb_bit_buffer_view&);
template void ldpc_encoder_packed_avx2::encodeCore<BYTE_ALIGNED_LEQ_256>(ocudu::lsb_bit_buffer_view&, ocudu::lsb_bit_buffer_view&);

void ldpc_encoder_packed_avx2::encodeCodeBlockCore(const ocudu::ldpc_encoder::configuration& cfg,
                                                   ocudu::lsb_bit_buffer_view&                         codeBlock)
{
  init(cfg);
  if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_GT_256, 1)) {
    encodeCore<BYTE_ALIGNED_GT_256>(codeBlock, m_coreOutput);
  } else if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_LEQ_256, 1)) {
    encodeCore<BYTE_ALIGNED_LEQ_256>(codeBlock, m_coreOutput);
  } else {
    encode_core_unaligned(codeBlock,
                          m_coreOutput,
                          m_tmp,
                          m_parity_inner,
                          m_unalignedDataAndCoreBits,
                          m_zMask,
                          [this](auto& tmp, auto& parity_inner, auto& input_vec) {
                            dispatchInnerInv<true>(tmp, parity_inner, input_vec);
                          });
  }
}

// Compute consecutive extension nodes and append to dest (SIMD paths only).
template <LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::computeExtensionNodes(ocudu::lsb_bit_buffer_view& dest,
                                                     uint32_t          startNodeIdx,
                                                     uint32_t          bitInFirst,
                                                     uint32_t          totalBits) const
{
  const auto Zc         = m_Zc;
  const auto bytesPerZc = Zc / 8;
  const auto nodeCount  = (totalBits + bitInFirst + Zc - 1) / Zc;

  static constexpr bool          isGt256    = (alignment == BYTE_ALIGNED_GT_256);
  [[maybe_unused]] const __m128i store_mask = _mm256_castsi256_si128(m_zMask.high);

  auto byteOffset = 0u;
  for (auto i = 0u; i != nodeCount; ++i, byteOffset += bytesPerZc) {
    const auto nodeIdx = startNodeIdx + i;
    const auto m       = ocudu::ldpc::bg_hr_parity_nodes + nodeIdx;
    const auto& row    = m_current_graph->get_adjacency_row(m);

    __m256i dataSimdLow  = _mm256_setzero_si256();
    __m256i dataSimdHigh = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= Kbase()) || (col == ocudu::ldpc::NO_EDGE)) {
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

    for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
      const uint16_t col    = static_cast<uint16_t>(Kbase() + k);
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
      store_simd_data384(m_extensionBuf, byteOffset, dataSimdLow, dataSimdHigh, store_mask);
    else
      store_simd_data256(m_extensionBuf, byteOffset, dataSimdLow, m_zMask.low, bytesPerZc);
  }

  dest.append_bits(m_extensionBuf.data(), totalBits, bitInFirst);
}

// Template version of writeCodeblockImpl dispatched by alignment (aligned paths only)
template <LiftSizeAlignment alignment>
void ldpc_encoder_packed_avx2::writeCodeblockImpl(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const
{
  const auto coreEnd = getCoreRegionBits();

  // 1) Copy core-region portion (if any)
  if (offset < coreEnd) {
    auto coreBits = std::min(numBits, coreEnd - offset);
    dest.append_bits(m_coreOutput, coreBits, offset);
    if (coreBits == numBits)
      return;
    offset = coreEnd;
    numBits -= coreBits;
  }

  // 2) Extension region: append core parity columns to twin-aligned data on-demand
  m_twin_aligned_data.resize(Kbase() * m_Zc * 2);
  for (uint32_t col = Kbase() - ocudu::ldpc::bg_punctured_nodes; col != Kbase() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes; ++col) {
    const uint32_t coreOutputByteOffset = m_per_col_byte_offset[col];
    m_twin_aligned_data.append_bits_aligned(m_coreOutput.data() + coreOutputByteOffset, m_Zc);
    m_twin_aligned_data.append_bits_aligned(m_coreOutput.data() + coreOutputByteOffset, m_Zc);
  }

  const uint32_t Zc        = m_Zc;
  const uint32_t extOffset = offset - coreEnd;

  computeExtensionNodes<alignment>(dest, extOffset / Zc, extOffset % Zc, numBits);
}

bool ldpc_encoder_packed_avx2::write_codeblock(ocudu::lsb_bit_buffer_view& dest, uint32_t offset, uint32_t numBits) const
{
  if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_GT_256, 1))
    writeCodeblockImpl<BYTE_ALIGNED_GT_256>(dest, offset, numBits);
  else if (__builtin_expect(m_liftSizeAlignment == BYTE_ALIGNED_LEQ_256, 1))
    writeCodeblockImpl<BYTE_ALIGNED_LEQ_256>(dest, offset, numBits);
  else
    write_codeblock_unaligned(dest,
                              offset,
                              numBits,
                              [this](ocudu::lsb_bit_buffer_view& out, uint32_t start_node_idx, uint32_t bit_in_first, uint32_t total_bits) {
                                compute_extension_nodes_unaligned(
                                    out, start_node_idx, bit_in_first, total_bits, m_unalignedDataAndCoreBits, m_zMask);
                              });

  return true;
}

// Explicit template instantiations for writeCodeblockImpl
template void
ldpc_encoder_packed_avx2::writeCodeblockImpl<BYTE_ALIGNED_GT_256>(ocudu::lsb_bit_buffer_view&, uint32_t, uint32_t) const;
template void
ldpc_encoder_packed_avx2::writeCodeblockImpl<BYTE_ALIGNED_LEQ_256>(ocudu::lsb_bit_buffer_view&, uint32_t, uint32_t) const;

} // namespace ocudu::ldpc::packed
