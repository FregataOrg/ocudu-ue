// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed avx2 definitions.

#include "ldpc_rate_matcher_packed_avx2.h"
#include <cstring>

namespace ocudu::ldpc::packed {

static inline void store_u32_unaligned(uint8_t* ptr, uint32_t value)
{
  std::memcpy(ptr, &value, sizeof(value));
}

ldpc_rate_matcher_packed_avx2::~ldpc_rate_matcher_packed_avx2() = default;

// SIMD function implementations (kept inline for performance)
template <unsigned Qm>
inline void ldpc_rate_matcher_packed_avx2::pack_avx2(__m256i v, uint8_t* output)
{
  // Common extraction: extract each byte position across all 32-bit lanes
  const uint32_t mask_val = (1U << Qm) - 1;
  const __m256i  mask_qm  = _mm256_set1_epi32(mask_val);
  __m256i        a        = _mm256_and_si256(v, mask_qm);
  __m256i        b        = _mm256_and_si256(_mm256_srli_epi32(v, 8), mask_qm);
  __m256i        c        = _mm256_and_si256(_mm256_srli_epi32(v, 16), mask_qm);
  __m256i        d        = _mm256_and_si256(_mm256_srli_epi32(v, 24), mask_qm);

  // Shift values into their slots
  __m256i b_sh, c_sh, d_sh;
  b_sh = _mm256_slli_epi32(b, Qm);
  c_sh = _mm256_slli_epi32(c, 2 * Qm);
  d_sh = _mm256_slli_epi32(d, 3 * Qm);

  // Combine: use add for Qm==6 (fields don't overlap), or for others
  __m256i out32;
  if constexpr (Qm == 6) {
    out32 = _mm256_add_epi32(a, b_sh);
    out32 = _mm256_add_epi32(out32, c_sh);
    out32 = _mm256_add_epi32(out32, d_sh);
  } else {
    out32 = _mm256_or_si256(a, b_sh);
    out32 = _mm256_or_si256(out32, c_sh);
    out32 = _mm256_or_si256(out32, d_sh);
  }

  __m128i lo = _mm256_castsi256_si128(out32);
  __m128i hi = _mm256_extracti128_si256(out32, 1);

  // Storage pattern depends on Qm
  if constexpr (Qm == 2) {
    const __m128i shuf                           = _mm_setr_epi8(0,
                                       4,
                                       8,
                                       12,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80);
    __m128i       res_lo                         = _mm_shuffle_epi8(lo, shuf);
    __m128i       res_hi                         = _mm_shuffle_epi8(hi, shuf);
    store_u32_unaligned(output + 0, static_cast<uint32_t>(_mm_cvtsi128_si32(res_lo)));
    store_u32_unaligned(output + 4, static_cast<uint32_t>(_mm_cvtsi128_si32(res_hi)));
  } else if constexpr (Qm == 4) {
    const __m128i shuf   = _mm_setr_epi8(0,
                                       1,
                                       4,
                                       5,
                                       8,
                                       9,
                                       12,
                                       13,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80,
                                       (char)0x80);
    __m128i       res_lo = _mm_shuffle_epi8(lo, shuf);
    __m128i       res_hi = _mm_shuffle_epi8(hi, shuf);
    _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 0), res_lo);
    _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 8), res_hi);
  } else if constexpr (Qm == 6) {
    const __m128i shuf_mask =
        _mm_setr_epi8(0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, (char)0x80, (char)0x80, (char)0x80, (char)0x80);
    __m128i res_lo = _mm_shuffle_epi8(lo, shuf_mask);
    __m128i res_hi = _mm_shuffle_epi8(hi, shuf_mask);
    _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 0), res_lo);
    __m128i tmp                                  = _mm_srli_si128(res_lo, 8);
    store_u32_unaligned(output + 8, static_cast<uint32_t>(_mm_cvtsi128_si32(tmp)));
    _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 12), res_hi);
    tmp                                           = _mm_srli_si128(res_hi, 8);
    store_u32_unaligned(output + 20, static_cast<uint32_t>(_mm_cvtsi128_si32(tmp)));
  }
}

inline void ldpc_rate_matcher_packed_avx2::pack_avx2_10(__m256i v0, __m256i v1, uint8_t output[40])
{
  // Combine v0 (bits 0-7) and v1 (bits 8-9) into 10-bit values in 16-bit lanes.
  // unpacklo/hi interleave bytes within each 128-bit lane:
  //   val_lo: lane0 = syms {0-7},  lane1 = syms {16-23}
  //   val_hi: lane0 = syms {8-15}, lane1 = syms {24-31}
  __m256i val_lo = _mm256_unpacklo_epi8(v0, v1);
  __m256i val_hi = _mm256_unpackhi_epi8(v0, v1);

  // Pack pairs of 10-bit values into 20 bits within 32-bit lanes
  const __m256i mult      = _mm256_set1_epi32(0x04000001); // {1, 1024} as signed 16-bit pair
  __m256i       pack20_lo = _mm256_madd_epi16(val_lo, mult);
  __m256i       pack20_hi = _mm256_madd_epi16(val_hi, mult);

  // Pack pairs of 20-bit values into 40 bits within 64-bit lanes
  const __m256i mask32 = _mm256_set1_epi64x(0xffffffff);
  __m256i       pack40_lo =
      _mm256_or_si256(_mm256_and_si256(pack20_lo, mask32), _mm256_slli_epi64(_mm256_srli_epi64(pack20_lo, 32), 20));
  __m256i pack40_hi =
      _mm256_or_si256(_mm256_and_si256(pack20_hi, mask32), _mm256_slli_epi64(_mm256_srli_epi64(pack20_hi, 32), 20));

  // Extract 128-bit halves.  Due to unpack lane ordering:
  //   lo_lo = syms 0-7,   lo_hi = syms 16-23
  //   hi_lo = syms 8-15,  hi_hi = syms 24-31
  __m128i lo_lo = _mm256_castsi256_si128(pack40_lo);
  __m128i lo_hi = _mm256_extracti128_si256(pack40_lo, 1);
  __m128i hi_lo = _mm256_castsi256_si128(pack40_hi);
  __m128i hi_hi = _mm256_extracti128_si256(pack40_hi, 1);

  // Store as overlapping 8-byte writes (5 bytes payload each).
  // Use _mm_storeh_pd for middle halves to avoid shift + store (1 µop vs 2).
  __m128d d_lo_lo = _mm_castsi128_pd(lo_lo);
  __m128d d_hi_lo = _mm_castsi128_pd(hi_lo);
  __m128d d_lo_hi = _mm_castsi128_pd(lo_hi);

  _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 0), lo_lo);  // syms 0-3
  _mm_storeh_pd(reinterpret_cast<double*>(output + 5), d_lo_lo);    // syms 4-7
  _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 10), hi_lo); // syms 8-11
  _mm_storeh_pd(reinterpret_cast<double*>(output + 15), d_hi_lo);   // syms 12-15
  _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 20), lo_hi); // syms 16-19
  _mm_storeh_pd(reinterpret_cast<double*>(output + 25), d_lo_hi);   // syms 20-23
  _mm_storel_epi64(reinterpret_cast<__m128i*>(output + 30), hi_hi); // syms 24-27
  // Extract high 64 bits and write only 5 bytes needed to complete 40-byte output (no buffer overflow)
  __m128i high_bytes = _mm_srli_si128(hi_hi, 8);
  memcpy(output + 35, &high_bytes, 5); // syms 28-31
}

inline __m256i ldpc_rate_matcher_packed_avx2::interleave_segment_0(const ocudu::lsb_bit_buffer_view& input,
                                                                    uint32_t                byte_offset_all,
                                                                    const uint8_t           bit_offset,
                                                                    const uint32_t          byte_offset)
{
  uint32_t input_segment = (bit_offset == 0 && byte_offset == 0)
                               ? extract_batch_size_bits_aligned(input, byte_offset_all)
                               : extract_batch_size_bits(input, byte_offset_all + byte_offset, bit_offset);
  __m256i  vec           = _mm256_set1_epi32(input_segment);
  vec                    = _mm256_and_si256(vec, m_bit_select);
  return _mm256_min_epu8(vec, m_one);
}

inline __m256i ldpc_rate_matcher_packed_avx2::interleave_segment_n(const ocudu::lsb_bit_buffer_view& input,
                                                                    uint32_t                byte_offset_all,
                                                                    const uint8_t           bit_offset,
                                                                    const uint32_t          byte_offset,
                                                                    int8_t                  seg)
{
  uint32_t input_segment = extract_batch_size_bits(input, byte_offset_all + byte_offset, bit_offset);
  __m256i  temp          = _mm256_set1_epi32(input_segment);
  temp                   = _mm256_and_si256(temp, m_bit_select);
  temp                   = _mm256_min_epu8(temp, m_one);
  return _mm256_slli_epi32(temp, seg); // place at bit-position seg
}

inline __m256i ldpc_rate_matcher_packed_avx2::shuffle_8x32(__m256i vec)
{
  vec = _mm256_shuffle_epi8(vec, m_perm_byte);
  return _mm256_permutevar8x32_epi32(vec, m_perm_lane);
}

template <unsigned Qm>
inline void ldpc_rate_matcher_packed_avx2::interleave_batch_qm(const ocudu::lsb_bit_buffer_view&    input,
                                                               uint32_t                   byte_offset_all,
                                                               ocudu::span<const uint8_t>  bit_offset,
                                                               ocudu::span<const uint32_t> byte_offset,
                                                               uint8_t*                   output)
{
  if constexpr (Qm == 10) {
    __m256i vec = interleave_segment_0(input, byte_offset_all);
    for (uint8_t seg = 1; seg != 8; ++seg) {
      __m256i temp = interleave_segment_n(input, byte_offset_all, bit_offset[seg], byte_offset[seg], seg);
      vec          = _mm256_or_si256(vec, temp);
    }
    __m256i vec2 = interleave_segment_0(input, byte_offset_all, bit_offset[8], byte_offset[8]);
    __m256i vec3 = interleave_segment_n(input, byte_offset_all, bit_offset[9], byte_offset[9], 1);
    vec2         = _mm256_or_si256(vec2, vec3);

    __m256i shuffled0 = shuffle_8x32(vec);
    __m256i shuffled1 = shuffle_8x32(vec2);
    pack_avx2_10(shuffled0, shuffled1, output);
  } else {
    __m256i vec = interleave_segment_0(input, byte_offset_all);
    for (uint8_t seg = 1; seg != Qm; ++seg) {
      __m256i temp = interleave_segment_n(input, byte_offset_all, bit_offset[seg], byte_offset[seg], seg);
      vec          = _mm256_or_si256(vec, temp);
    }
    __m256i shuffled = shuffle_8x32(vec);
    if constexpr (Qm == 8) {
      _mm256_storeu_si256(reinterpret_cast<__m256i*>(output), shuffled);
    } else if constexpr ((Qm == 6) || (Qm == 4) || (Qm == 2)) {
      pack_avx2<Qm>(shuffled, output);
    }
  }
}

template void ldpc_rate_matcher_packed_avx2::interleave_batch_qm<2>(const ocudu::lsb_bit_buffer_view&,
                                                                     uint32_t,
                                                                     ocudu::span<const uint8_t>,
                                                                     ocudu::span<const uint32_t>,
                                                                     uint8_t*);
template void ldpc_rate_matcher_packed_avx2::interleave_batch_qm<4>(const ocudu::lsb_bit_buffer_view&,
                                                                     uint32_t,
                                                                     ocudu::span<const uint8_t>,
                                                                     ocudu::span<const uint32_t>,
                                                                     uint8_t*);
template void ldpc_rate_matcher_packed_avx2::interleave_batch_qm<6>(const ocudu::lsb_bit_buffer_view&,
                                                                     uint32_t,
                                                                     ocudu::span<const uint8_t>,
                                                                     ocudu::span<const uint32_t>,
                                                                     uint8_t*);
template void ldpc_rate_matcher_packed_avx2::interleave_batch_qm<8>(const ocudu::lsb_bit_buffer_view&,
                                                                     uint32_t,
                                                                     ocudu::span<const uint8_t>,
                                                                     ocudu::span<const uint32_t>,
                                                                     uint8_t*);
template void ldpc_rate_matcher_packed_avx2::interleave_batch_qm<10>(const ocudu::lsb_bit_buffer_view&,
                                                                      uint32_t,
                                                                      ocudu::span<const uint8_t>,
                                                                      ocudu::span<const uint32_t>,
                                                                      uint8_t*);

} // namespace ocudu::ldpc::packed
