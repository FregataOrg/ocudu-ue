// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Bit-reversal utility: MSB-first <-> LSB-first byte-level conversion.
#pragma once

#include <cstdint>
#ifdef __x86_64__
#include <immintrin.h>
#endif

namespace ocudu {
namespace ldpc_bit {

namespace detail {

/// Compile-time 256-entry LUT: entry[i] is byte i with its bits reversed.
struct RevTable {
  uint8_t t[256];
  constexpr RevTable() : t{}
  {
    for (unsigned i = 0; i < 256; ++i) {
      uint8_t v = static_cast<uint8_t>(i);
      v         = static_cast<uint8_t>(((v & 0xf0) >> 4) | ((v & 0x0f) << 4));
      v         = static_cast<uint8_t>(((v & 0xcc) >> 2) | ((v & 0x33) << 2));
      v         = static_cast<uint8_t>(((v & 0xaa) >> 1) | ((v & 0x55) << 1));
      t[i]      = v;
    }
  }
};
inline constexpr RevTable rev_table{};

} // namespace detail

/// Reverse bits within each byte: MSB-first <-> LSB-first conversion for \p nbytes bytes.
inline void reverse_bits_per_byte(uint8_t* __restrict dst, const uint8_t* __restrict src, unsigned nbytes)
{
  unsigned i = 0;
#if defined(__AVX512F__) && defined(__AVX512BW__)
  static const uint8_t lut_bytes_512[64] = {0, 8,  4, 12, 2, 10, 6, 14, 1, 9,  5, 13, 3, 11, 7, 15, 0, 8,  4, 12, 2, 10,
                                            6, 14, 1, 9,  5, 13, 3, 11, 7, 15, 0, 8,  4, 12, 2, 10, 6, 14, 1, 9,  5, 13,
                                            3, 11, 7, 15, 0, 8,  4, 12, 2, 10, 6, 14, 1, 9,  5, 13, 3, 11, 7, 15};
  const __m512i        lo_mask_512       = _mm512_set1_epi8(0x0f);
  const __m512i        lut_512           = _mm512_loadu_si512(reinterpret_cast<const void*>(lut_bytes_512));
  for (; i + 64 <= nbytes; i += 64) {
    __m512i v  = _mm512_loadu_si512(reinterpret_cast<const void*>(src + i));
    __m512i lo = _mm512_and_si512(v, lo_mask_512);
    __m512i hi = _mm512_and_si512(_mm512_srli_epi16(v, 4), lo_mask_512);
    __m512i r =
        _mm512_or_si512(_mm512_slli_epi16(_mm512_shuffle_epi8(lut_512, lo), 4), _mm512_shuffle_epi8(lut_512, hi));
    _mm512_storeu_si512(reinterpret_cast<void*>(dst + i), r);
  }
#endif
#if defined(__AVX2__)
  const __m256i lo_mask = _mm256_set1_epi8(0x0f);
  const __m256i lut     = _mm256_setr_epi8(
      0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15, 0, 8, 4, 12, 2, 10, 6, 14, 1, 9, 5, 13, 3, 11, 7, 15);
  for (; i + 32 <= nbytes; i += 32) {
    __m256i v  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(src + i));
    __m256i lo = _mm256_and_si256(v, lo_mask);
    __m256i hi = _mm256_and_si256(_mm256_srli_epi16(v, 4), lo_mask);
    __m256i r  = _mm256_or_si256(_mm256_slli_epi16(_mm256_shuffle_epi8(lut, lo), 4), _mm256_shuffle_epi8(lut, hi));
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(dst + i), r);
  }
#endif
  for (; i < nbytes; ++i) {
    dst[i] = detail::rev_table.t[src[i]];
  }
}

} // namespace ldpc_bit
} // namespace ocudu
