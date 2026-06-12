// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc z data packed avx2 declarations.

#pragma once
#include "../simd_support.h"
#include "ocudu/adt/bit_buffer.h"
#include <cstring>
#include <immintrin.h>

namespace ocudu::ldpc::packed::z_data {

constexpr std::size_t MAX_LIFTING_SIZE_BYTES     = 48;
constexpr uint32_t    BITWISE_SHIFT_OP_THRESHOLD = 8; // threshold for when to switch to bitwise shifts from byte shifts
constexpr uint32_t    LOG2_BITWISE_SHIFT_OP_THRESHOLD =
    3; // log2 of the above threshold, used for shift amounts in bitwise shift operations
constexpr uint32_t BITWISE_SHIFT_OP_THRESHOLD_BYTES =
    BITWISE_SHIFT_OP_THRESHOLD /
    8; // threshold for when to switch to bitwise shifts from byte shifts, expressed in bytes
constexpr uint32_t LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES =
    LOG2_BITWISE_SHIFT_OP_THRESHOLD -
    3; // log2 of the above threshold in bytes, used for shift amounts in bitwise shift operations
// Lightweight mask pair derived from lift size Z, shared across all ldpc_z_data
// instances with the same Z. Store once per encoder; pass by const reference.
struct z_mask {
  __m256i  low   = _mm256_setzero_si256();
  __m256i  high  = _mm256_setzero_si256();
  uint64_t low64 = 0; // lowest 64 bits of `low` for quick scalar access

  static z_mask from_z_size(uint16_t nof_bits_z)
  {
    alignas(64) uint32_t mask[(256 * 2) / 32] = {0};
    const uint16_t       nof_words            = static_cast<uint16_t>((nof_bits_z + 31) / 32);
    for (uint16_t array_idx = 0; array_idx != nof_words; ++array_idx) {
      uint16_t bit_start    = array_idx * 32;
      uint16_t remaining    = (nof_bits_z > bit_start) ? static_cast<uint16_t>(nof_bits_z - bit_start) : 0;
      uint16_t bits_in_word = (remaining >= 32) ? 32 : remaining;
      mask[array_idx]       = (bits_in_word == 32) ? 0xffffffffu : ((1u << bits_in_word) - 1u);
    }
    z_mask m;
    m.low  = _mm256_load_si256(reinterpret_cast<__m256i*>(mask));
    m.high = _mm256_load_si256(&reinterpret_cast<__m256i*>(mask)[1]);
    // Precompute lowest 64 bits of the mask for fast scalar checks
    m.low64 = static_cast<uint64_t>(mask[0]) | (static_cast<uint64_t>(mask[1]) << 32);
    return m;
  }
};

class ldpc_z_data
{
public:
  uint16_t m_z_nof_bits{0}; // Max 384 defined by 3GPP
  // 384/32 = 12 and SIMD 384/128 = 3 -> + 1 make sure no illegal mem access
  // (4*128)/32 = 16
  alignas(64) uint8_t m_data[64] = {0};

  ldpc_z_data() = default;

  void resize_z(uint16_t z) { m_z_nof_bits = z; }

  ldpc_z_data(const ldpc_z_data&)                = default;
  ldpc_z_data(ldpc_z_data&&) noexcept            = default;
  ldpc_z_data& operator=(const ldpc_z_data&)     = default;
  ldpc_z_data& operator=(ldpc_z_data&&) noexcept = default;

  inline void store_simd(const __m256i& data_simd_low, const __m256i& data_simd_high)
  {
    _mm256_store_si256(reinterpret_cast<__m256i*>(m_data), data_simd_low);
    __m128i high_lower_128 = _mm256_castsi256_si128(data_simd_high);
    _mm_store_si128(reinterpret_cast<__m128i*>(m_data + AVX2_SIZE_BYTE), high_lower_128);
  }

  inline void store_simd(const __m256i& data_simd_low)
  {
    _mm256_store_si256(reinterpret_cast<__m256i*>(m_data), data_simd_low);
  }
};

// SIMD circular-shift operations on twin-aligned data buffers.
// Separated from ldpc_z_data (which is a pure data container) since these are stateless free functions that operate on
// ocudu::bit_buffer/SIMD registers.
namespace ldpc_circ_shift {

// AVX2 path: 1-register kernel (Z <= 256): loads two adjacent __m256i, shift-combines into result.
inline __m256i shift_combine_leq256(const uint8_t* data_ptr, uint16_t num_bit_positions)
{
  uint16_t shift_amount_bytes = (num_bit_positions >> LOG2_BITWISE_SHIFT_OP_THRESHOLD)
                                << LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES;
  const uint8_t* base           = data_ptr + shift_amount_bytes;
  __m256i        low            = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base));
  uint16_t       shift_bits_rem = num_bit_positions % BITWISE_SHIFT_OP_THRESHOLD;
  if (shift_bits_rem == 0)
    return low;
  __m256i        low_p1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  const uint16_t rshift = BITWISE_SHIFT_OP_THRESHOLD - shift_bits_rem;
  const __m256i  sr_mask = _mm256_set1_epi8(static_cast<int8_t>(0xFF >> rshift));
  return _mm256_or_si256(_mm256_and_si256(_mm256_srli_epi16(low_p1, rshift), sr_mask),
                         _mm256_andnot_si256(sr_mask, _mm256_slli_epi16(low, shift_bits_rem)));
}

// AVX2 path: 2-register kernel (Z > 256): loads two adjacent __m256i + two __m128i, shift-combines into
// result_low/result_high.
inline void
shift_combine_gt256(const uint8_t* data_ptr, uint16_t num_bit_positions, __m256i& result_low, __m256i& result_high)
{
  uint16_t shift_amount_bytes = (num_bit_positions >> LOG2_BITWISE_SHIFT_OP_THRESHOLD)
                                << LOG2_BITWISE_SHIFT_OP_THRESHOLD_BYTES;
  const uint8_t* base           = data_ptr + shift_amount_bytes;
  __m256i        low            = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base));
  __m128i        high           = _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + AVX2_SIZE_BYTE));
  uint16_t       shift_bits_rem = num_bit_positions % BITWISE_SHIFT_OP_THRESHOLD;
  if (shift_bits_rem == 0) {
    result_low  = low;
    result_high = _mm256_castsi128_si256(high);
    return;
  }
  __m256i low_p1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(base + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  __m128i high_p1 =
      _mm_loadu_si128(reinterpret_cast<const __m128i*>(base + AVX2_SIZE_BYTE + BITWISE_SHIFT_OP_THRESHOLD_BYTES));
  const uint16_t rshift     = BITWISE_SHIFT_OP_THRESHOLD - shift_bits_rem;
  const __m256i  sr_mask    = _mm256_set1_epi8(static_cast<int8_t>(0xFF >> rshift));
  const __m128i  sr_mask128 = _mm256_castsi256_si128(sr_mask);
  result_low                = _mm256_or_si256(_mm256_and_si256(_mm256_srli_epi16(low_p1, rshift), sr_mask),
                               _mm256_andnot_si256(sr_mask, _mm256_slli_epi16(low, shift_bits_rem)));
  result_high =
      _mm256_castsi128_si256(_mm_or_si128(_mm_and_si128(_mm_srli_epi16(high_p1, rshift), sr_mask128),
                                          _mm_andnot_si128(sr_mask128, _mm_slli_epi16(high, shift_bits_rem))));
}

// Circular shift + accumulate for Z > 256, reading from twin-aligned ocudu::bit_buffer
inline void circshift_accu_gt256_twin(uint16_t                 num_bit_positions,
                                      const ocudu::bit_buffer& b,
                                      uint32_t                 byte_offset,
                                      __m256i&                 xlow,
                                      __m256i&                 xhigh)
{
  __m256i shifted_low, shifted_high;
  shift_combine_gt256(b.data() + byte_offset * 2, num_bit_positions, shifted_low, shifted_high);
  xlow  = _mm256_xor_si256(xlow, shifted_low);
  xhigh = _mm256_xor_si256(xhigh, shifted_high);
}

// Circular shift + accumulate for Z <= 256, reading from twin-aligned ocudu::bit_buffer
inline void circshift_accu_leq256_twin(uint16_t                 num_bit_positions,
                                       const ocudu::bit_buffer& b,
                                       uint32_t                 byte_offset,
                                       __m256i&                 xlow,
                                       const z_mask&            mask)
{
  xlow = _mm256_and_si256(_mm256_xor_si256(xlow, shift_combine_leq256(b.data() + byte_offset * 2, num_bit_positions)),
                          mask.low);
}

// Pure circular shift for Z <= 256, using local twin-aligned temp buffer
inline void
circshift_leq256_twin(uint16_t num_bit_positions, __m256i& xlow, const z_mask& mask, const uint32_t lift_size_bytes)
{
  alignas(32) uint8_t temp[AVX2_SIZE_BYTE * 2];
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp), xlow);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp + lift_size_bytes), xlow);
  xlow = _mm256_and_si256(shift_combine_leq256(temp, num_bit_positions), mask.low);
}

// Pure circular shift for Z > 256, using local twin-aligned temp buffer
inline void circshift_gt256_twin(uint16_t       num_bit_positions,
                                 __m256i&       xlow,
                                 __m256i&       xhigh,
                                 const __m128i& mask,
                                 const uint32_t lift_size_bytes)
{
  alignas(32) uint8_t temp[MAX_LIFTING_SIZE_BYTES * 2];
  __m128i             simd_data_high_128 = _mm256_castsi256_si128(xhigh);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp), xlow);
  _mm_maskstore_epi32(reinterpret_cast<int*>(temp + AVX2_SIZE_BYTE), mask, simd_data_high_128);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(temp + lift_size_bytes), xlow);
  _mm_maskstore_epi32(reinterpret_cast<int*>(temp + AVX2_SIZE_BYTE + lift_size_bytes), mask, simd_data_high_128);
  shift_combine_gt256(temp, num_bit_positions, xlow, xhigh);
}
} // namespace ldpc_circ_shift

// AVX2-specific SIMD store helpers for ocudu::bit_buffer (only used in AVX2 encoder)
inline void
store_simd_data256(ocudu::bit_buffer& dest, uint32_t dest_byte_idx, __m256i simd_data, __m256i mask, uint32_t num_bytes)
{
  alignas(32) uint8_t temp[AVX2_SIZE_BYTE];
  _mm256_store_si256(reinterpret_cast<__m256i*>(temp), _mm256_and_si256(simd_data, mask));
  std::memcpy(&dest.data()[dest_byte_idx], temp, num_bytes);
}

inline void store_simd_data384(ocudu::bit_buffer& dest,
                               uint32_t           dest_byte_idx,
                               __m256i            simd_data_low,
                               __m256i            simd_data_high,
                               __m128i            mask_high)
{
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(&dest.data()[dest_byte_idx]), simd_data_low);
  __m128i simd_data_high128 = _mm256_castsi256_si128(simd_data_high);
  _mm_maskstore_epi32(
      reinterpret_cast<int*>(&dest.data()[dest_byte_idx + AVX2_SIZE_BYTE]), mask_high, simd_data_high128);
}

} // namespace ocudu::ldpc::packed::z_data
