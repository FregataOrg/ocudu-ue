// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc z data packed avx2 declarations.

#pragma once
#include "ocudu/adt/lsb_bit_buffer.h"
#include <cstring>
#include <immintrin.h>

namespace ocudu::ldpc::packed::ldpc_z_data {

constexpr std::size_t AVX2_REG_SIZE_BYTES     = 32;
constexpr std::size_t MAX_LIFTING_SIZE_BYTES  = 48;
constexpr uint32_t BITWISE_SHIFT_OP_THRESHOLD = 32; // threshold for when to switch to bitwise shifts from byte shifts
constexpr uint32_t LOG2_BITWISE_SHIFT_OP_THRESHOLD =
    5; // log2 of the above threshold, used for shift amounts in bitwise shift operations
constexpr uint32_t BITWISE_SHIFT_OP_THRESHOLD_BYTES =
    BITWISE_SHIFT_OP_THRESHOLD /
    8; // threshold for when to switch to bitwise shifts from byte shifts, expressed in bytes
constexpr uint32_t LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES =
    LOG2_BITWISE_SHIFT_OP_THRESHOLD -
    3; // log2 of the above threshold in bytes, used for shift amounts in bitwise shift operations
constexpr std::size_t AVX2_REGISTER_BYTES = 32;

// Lightweight mask pair derived from lift size Z, shared across all LdpcZData
// instances with the same Z. Store once per encoder; pass by const reference.
struct ZMask {
  __m256i  low   = _mm256_setzero_si256();
  __m256i  high  = _mm256_setzero_si256();
  uint64_t low64 = 0; // lowest 64 bits of `low` for quick scalar access

  static ZMask fromZSize(uint16_t numOfBits_Z)
  {
    alignas(64) uint32_t mask[(256 * 2) / 32] = {0};
    const uint16_t       nof_words            = static_cast<uint16_t>((numOfBits_Z + 31) / 32);
    for (uint16_t arrayIdx = 0; arrayIdx != nof_words; ++arrayIdx) {
      constexpr uint32_t ALL_BITS_32  = 0xffffffff;
      const uint32_t     numBitsEmpty = 32 - (numOfBits_Z - (arrayIdx * 32));
      mask[arrayIdx]                  = numBitsEmpty < 32 ? ALL_BITS_32 >> numBitsEmpty : ALL_BITS_32;
    }
    ZMask m;
    m.low  = _mm256_load_si256(reinterpret_cast<__m256i*>(mask));
    m.high = _mm256_load_si256(&reinterpret_cast<__m256i*>(mask)[1]);
    // Precompute lowest 64 bits of the mask for fast scalar checks
    m.low64 = static_cast<uint64_t>(mask[0]) | (static_cast<uint64_t>(mask[1]) << 32);
    return m;
  }
};

class LdpcZData
{
public:
  uint16_t m_Z_numOfBits{0}; // Max 384 defined by 3GPP
  // 384/32 = 12 and SIMD 384/128 = 3 -> + 1 make sure no illegal mem access
  // (4*128)/32 = 16
  alignas(64) uint8_t m_data[64] = {0};

  LdpcZData() = default;

  void setZSize(uint16_t z) { m_Z_numOfBits = z; }

  LdpcZData(const LdpcZData&)                = default;
  LdpcZData(LdpcZData&&) noexcept            = default;
  LdpcZData& operator=(const LdpcZData&)     = default;
  LdpcZData& operator=(LdpcZData&&) noexcept = default;

  inline void store_simd(const __m256i& dataSimdLow, const __m256i& dataSimdHigh)
  {
    _mm256_store_si256(reinterpret_cast<__m256i*>(m_data), dataSimdLow);
    __m128i highLower128 = _mm256_castsi256_si128(dataSimdHigh);
    _mm_store_si128(reinterpret_cast<__m128i*>(m_data + AVX2_REG_SIZE_BYTES), highLower128);
  }

  inline void store_simd(const __m256i& dataSimdLow)
  {
    _mm256_store_si256(reinterpret_cast<__m256i*>(m_data), dataSimdLow);
  }

  inline void store64(uint64_t data, const ZMask& mask) { *reinterpret_cast<uint64_t*>(m_data) = data & mask.low64; }

  // circular shift function of member data for Z <= 64
  inline void circshift_leq64(uint16_t numBitPositions, const ZMask& mask)
  {
    uint64_t data = *reinterpret_cast<const uint64_t*>(m_data);
    circshift_leq64(numBitPositions, data, mask);
    store64(data, mask);
  }

  inline void circshift_leq64(uint16_t numBitPositions, uint64_t& data, const ZMask& mask)
  {
    uint64_t dataLeft  = data << (m_Z_numOfBits - numBitPositions);
    uint64_t dataRight = data >> numBitPositions;
    data               = dataLeft | dataRight; // combine the shifted results
    data &= mask.low64;                        // apply mask for valid bits
  }

  inline void circshift_accu_leq64(uint16_t numBitPositions, const LdpcZData& b, uint64_t& data, const ZMask& mask)
  {
    // b: input LdpcZdata vector to shift
    // data: uint64_t accumulator
    // numBitPositions: number of bit positions to shift
    // mask: mask for valid bits in the data (derived from Z size)

    // Load input to be shifted
    uint64_t out = *reinterpret_cast<const uint64_t*>(b.m_data);
    out &= mask.low64; // apply mask for valid bits

    // Apply circular shift
    circshift_leq64(numBitPositions, out, mask);

    // XOR (ACCUMULATE)
    data ^= out;
  }

  void shiftRight(uint16_t numBitPositions)
  {
    assert(numBitPositions < 8 && "shiftRight: caller must pass sub-byte shift (0-7)");
    if (numBitPositions == 0)
      return;

    // (x/32)+1, spitDataIntoLiftSizeParts() adds 0-7 more bits than m_Z_numOfBits
    const uint16_t numOfArrayEntries = (m_Z_numOfBits >> 5) + 1;
    const auto     inputData32b      = reinterpret_cast<uint32_t*>(m_data);
    for (uint16_t i = 0; i != numOfArrayEntries; ++i) {
      inputData32b[i] = (inputData32b[i] >> numBitPositions) | (inputData32b[i + 1] << (32 - numBitPositions));
    }
  }
};

// SIMD circular-shift operations on twin-aligned data buffers.
// Separated from LdpcZData (which is a pure data container) since these are stateless free functions that operate on
// ocudu::lsb_bit_buffer_view/SIMD registers.
namespace LdpcCircShift {
// 1-register kernel (Z <= 256): loads two adjacent __m256i, shift-combines into result
inline __m256i shift_combine_leq256(const uint8_t* data_ptr, uint16_t numBitPositions)
{
  uint16_t shiftAmountBytes = (numBitPositions >> LOG2_BITWISE_SHIFT_OP_THRESHOLD)
                              << LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES;
  const uint8_t* base         = data_ptr + shiftAmountBytes;
  __m256i        low          = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base));
  uint16_t       shiftBitsRem = numBitPositions % BITWISE_SHIFT_OP_THRESHOLD;
  if (shiftBitsRem == 0)
    return low;
  __m256i low_p1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  return _mm256_or_si256(_mm256_slli_epi32(low_p1, BITWISE_SHIFT_OP_THRESHOLD - shiftBitsRem),
                         _mm256_srli_epi32(low, shiftBitsRem));
}

// 2-register kernel (Z > 256): loads two adjacent __m256i + two __m128i, shift-combines into resultLow/resultHigh
inline void
shift_combine_gt256(const uint8_t* data_ptr, uint16_t numBitPositions, __m256i& resultLow, __m256i& resultHigh)
{
  uint16_t shiftAmountBytes = (numBitPositions >> LOG2_BITWISE_SHIFT_OP_THRESHOLD)
                              << LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES;
  const uint8_t* base         = data_ptr + shiftAmountBytes;
  __m256i        low          = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base));
  __m128i        high         = _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + AVX2_REG_SIZE_BYTES));
  uint16_t       shiftBitsRem = numBitPositions % BITWISE_SHIFT_OP_THRESHOLD;
  if (shiftBitsRem == 0) {
    resultLow  = low;
    resultHigh = _mm256_castsi128_si256(high);
    return;
  }
  __m256i low_p1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  __m128i high_p1 =
      _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + AVX2_REG_SIZE_BYTES + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  resultLow  = _mm256_or_si256(_mm256_slli_epi32(low_p1, BITWISE_SHIFT_OP_THRESHOLD - shiftBitsRem),
                              _mm256_srli_epi32(low, shiftBitsRem));
  resultHigh = _mm256_castsi128_si256(_mm_or_si128(_mm_slli_epi32(high_p1, BITWISE_SHIFT_OP_THRESHOLD - shiftBitsRem),
                                                   _mm_srli_epi32(high, shiftBitsRem)));
}

// Circular shift + accumulate for Z > 256, reading from twin-aligned ocudu::lsb_bit_buffer_view
inline void circshift_accu_gt256_twin(uint16_t                          numBitPositions,
                                      const ocudu::lsb_bit_buffer_view& b,
                                      uint32_t                          byteOffset,
                                      __m256i&                          xlow,
                                      __m256i&                          xhigh)
{
  __m256i shiftedLow, shiftedHigh;
  shift_combine_gt256(b.data() + byteOffset * 2, numBitPositions, shiftedLow, shiftedHigh);
  xlow  = _mm256_xor_si256(xlow, shiftedLow);
  xhigh = _mm256_xor_si256(xhigh, shiftedHigh);
}

// Circular shift + accumulate for Z <= 256, reading from twin-aligned ocudu::lsb_bit_buffer_view
inline void circshift_accu_leq256_twin(uint16_t                          numBitPositions,
                                       const ocudu::lsb_bit_buffer_view& b,
                                       uint32_t                          byteOffset,
                                       __m256i&                          xlow,
                                       const ZMask&                      mask)
{
  xlow = _mm256_and_si256(_mm256_xor_si256(xlow, shift_combine_leq256(b.data() + byteOffset * 2, numBitPositions)),
                          mask.low);
}

// Pure circular shift for Z <= 256, using local twin-aligned temp buffer
inline void
circshift_leq256_twin(uint16_t numBitPositions, __m256i& xlow, const ZMask& mask, const uint32_t liftSizeBytes)
{
  alignas(32) uint8_t temp[AVX2_REG_SIZE_BYTES * 2];
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp), xlow);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp + liftSizeBytes), xlow);
  xlow = _mm256_and_si256(shift_combine_leq256(temp, numBitPositions), mask.low);
}

// Pure circular shift for Z > 256, using local twin-aligned temp buffer
inline void circshift_gt256_twin(uint16_t       numBitPositions,
                                 __m256i&       xlow,
                                 __m256i&       xhigh,
                                 const __m128i& mask,
                                 const uint32_t liftSizeBytes)
{
  alignas(32) uint8_t temp[MAX_LIFTING_SIZE_BYTES * 2];
  __m128i             simdDataHigh128 = _mm256_castsi256_si128(xhigh);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp), xlow);
  _mm_maskstore_epi32(reinterpret_cast<int*>(temp + AVX2_REG_SIZE_BYTES), mask, simdDataHigh128);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp + liftSizeBytes), xlow);
  _mm_maskstore_epi32(reinterpret_cast<int*>(temp + AVX2_REG_SIZE_BYTES + liftSizeBytes), mask, simdDataHigh128);
  shift_combine_gt256(temp, numBitPositions, xlow, xhigh);
}
} // namespace LdpcCircShift

// AVX2-specific SIMD store helpers for ocudu::lsb_bit_buffer_view (only used in AVX2 encoder)
inline void store_simd_data256(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    dest_byte_idx,
                               __m256i                     simd_data,
                               __m256i                     mask,
                               uint32_t                    num_bytes)
{
  alignas(32) uint8_t temp[AVX2_REGISTER_BYTES];
  _mm256_store_si256(reinterpret_cast<__m256i*>(temp), _mm256_and_si256(simd_data, mask));
  std::memcpy(&dest.data()[dest_byte_idx], temp, num_bytes);
}

inline void store_simd_data384(ocudu::lsb_bit_buffer_view& dest,
                               uint32_t                    dest_byte_idx,
                               __m256i                     simd_data_low,
                               __m256i                     simd_data_high,
                               __m128i                     mask_high)
{
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(&dest.data()[dest_byte_idx]), simd_data_low);
  __m128i simd_data_high128 = _mm256_castsi256_si128(simd_data_high);
  _mm_maskstore_epi32(
      reinterpret_cast<int*>(&dest.data()[dest_byte_idx + AVX2_REGISTER_BYTES]), mask_high, simd_data_high128);
}

} // namespace ocudu::ldpc::packed::ldpc_z_data
