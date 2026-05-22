// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed avx2 declarations.

#pragma once
#include "ldpc_rate_matcher_packed_base.h"
#include <immintrin.h>

namespace ocudu::ldpc::packed {
// Alias type for safe type-punned stores — compiles to direct mov at all -O levels
using uint32_alias __attribute__((may_alias)) = uint32_t;

class ldpc_rate_matcher_packed_avx2 : public ldpc_rate_matcher_packed_base<ldpc_rate_matcher_packed_avx2>
{
public:
  // Default constructor
  ldpc_rate_matcher_packed_avx2() = default;

  // On-demand variant: the encoder provides core-encoded output internally and computes
  // extension parity nodes lazily during bit selection (only when needed for the current RV/bit set).
  void doRateMatching(const ocudu::codeblock_metadata& cfg,
                      unsigned                         output_bits,
                      const ldpc_encoder_packed&       encoder,
                      ldpc_packed_bits&                temp,
                      ldpc_packed_bits&                output) override;

private:
  friend class ldpc_rate_matcher_packed_base<ldpc_rate_matcher_packed_avx2>;

  // SIMD packing helpers - implementations in .cpp file
  template <unsigned Qm>
  static inline void pack_avx2(__m256i v, uint8_t* output);

  static inline void pack_avx2_10(__m256i v0, __m256i v1, uint8_t output[40]);

  // Read and interleave segment 0 - implementations in .cpp file
  static inline __m256i interleave_segment_0_variantA(const ldpc_packed_bits& input,
                                                      uint32_t                byteOffsetAll,
                                                      const uint8_t           bitOffset  = 0,
                                                      const uint32_t          byteOffset = 0);

  static inline __m256i interleave_segment_0_variantB(const ldpc_packed_bits& input,
                                                      uint32_t                byteOffsetAll,
                                                      const uint8_t           bitOffset  = 0,
                                                      const uint32_t          byteOffset = 0);

  static inline __m256i interleave_segment_n_variantA(const ldpc_packed_bits& input,
                                                      uint32_t                byteOffsetAll,
                                                      const uint8_t           bitOffset,
                                                      const uint32_t          byteOffset,
                                                      int8_t                  seg);

  static inline __m256i interleave_segment_n_variantB(const ldpc_packed_bits& input,
                                                      uint32_t                byteOffsetAll,
                                                      const uint8_t           bitOffset,
                                                      const uint32_t          byteOffset,
                                                      int8_t                  seg);

  static inline __m256i shuffle_8x32(__m256i vec);

  template <unsigned Qm>
  static inline void interleave_bytes_Qm(const ldpc_packed_bits&    input,
                                         uint32_t                   byteOffsetAll,
                                         ocudu::span<const uint8_t>  bitOffset,
                                         ocudu::span<const uint32_t> byteOffset,
                                         uint8_t*                   output);

  static inline const __m256i m_bit_select = _mm256_setr_epi32(0x01010101,
                                                               0x02020202,
                                                               0x04040404,
                                                               0x08080808,
                                                               0x10101010,
                                                               0x20202020,
                                                               0x40404040,
                                                               static_cast<int>(0x80808080u));
  static inline const __m256i m_one        = _mm256_set1_epi8(1);
  static inline const __m256i m_shift_val  = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
  static inline const __m256i m_perm_byte  = _mm256_setr_epi8(0,
                                                             4,
                                                             8,
                                                             12,
                                                             2,
                                                             6,
                                                             10,
                                                             14,
                                                             1,
                                                             5,
                                                             9,
                                                             13,
                                                             3,
                                                             7,
                                                             11,
                                                             15,
                                                             16,
                                                             20,
                                                             24,
                                                             28,
                                                             18,
                                                             22,
                                                             26,
                                                             30,
                                                             17,
                                                             21,
                                                             25,
                                                             29,
                                                             19,
                                                             23,
                                                             27,
                                                             31);
  static inline const __m256i m_perm_lane  = _mm256_setr_epi32(0, 4, 2, 6, 1, 5, 3, 7);
  static inline const __m256i m_mask       = _mm256_set1_epi32(0x01010101);
};
} // namespace ocudu::ldpc::packed
