// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief AVX512 support for LDPC.
///
/// Builds upon \ref simd_support.h and specializes functions and templates for AVX512 registers.

#pragma once

#include "avx2_support.h"

namespace ocudu {

namespace detail {

template <typename simdWrapper, typename storageType>
simd512_type simd_span<simdWrapper, storageType>::get_at(help_type<simd512_wrapper> /**/, unsigned pos) const
{
  ocudu_assert(pos < view_length, "Index {} out of bound.", pos);
  return _mm512_loadu_si512(reinterpret_cast<const __m512i*>(array_ptr) + pos);
}

template <typename simdWrapper, typename storageType>
void simd_span<simdWrapper, storageType>::set_at(unsigned pos, simd512_type val)
{
  static_assert(SIMD_SIZE_BYTE == AVX512_SIZE_BYTE, "Cannot set an AVX2 vector with an AVX512 vector.");
  ocudu_assert(pos < view_length, "Index {} out of bound.", pos);
  _mm512_storeu_si512(reinterpret_cast<__m512i*>(array_ptr) + pos, val);
}

} // namespace detail

namespace mm512 {

using avx512_span       = detail::simd_span<detail::simd512_wrapper, int8_t>;
using avx512_const_span = detail::simd_span<detail::simd512_wrapper, const int8_t>;

/// \brief Scales packed 8-bit integers in \c a by the scaling factor \c sf.
///
/// The results are rounded to the nearest integer with halfway cases away from zero, similar to std::round. However,
/// since the scaling factor is quantized in 15 bits, the result can differ from std::round by one in near-halfway
/// cases.
///
/// Values of \c a larger than \c max or smaller than \c -max are forwarded unaltered.
/// \param[in] a   Vector of packed 8-bit integers.
/// \param[in] sf  Scaling factor (0, 1].
/// \param[in] max Maximum input value (in absolute value) to which the scaling is applied [0, 127).
/// \return    Vector of packed 8-bit integers with the scaling result.
inline __m512i scale_epi8(__m512i a, float sf, uint8_t max)
{
  ocudu_assert((sf > 0) && (sf <= 1), "Scaling factor out of range.");
  ocudu_assert(max < 127, "Parameter max out of range.");

  if (sf >= .9999f) {
    return a;
  }

  // Masks for extracting low/high bytes within each 16-bit lane.
  __m512i mask_even_epi8 = _mm512_set1_epi16(0x00ff);
  __m512i mask_odd_epi8  = _mm512_set1_epi16(0xff00);

  // Scaling to convert the input scaling factor from floating-point to signed 16-bit integer.
  static constexpr float float_to_int16_scaling = pow2(15);

  // Store in a register the input scaling factor in signed 16-bit integer form.
  __m512i sf_epi16 = _mm512_set1_epi16(static_cast<int16_t>(sf * float_to_int16_scaling));

  // Split 8-bit values from packed form into 16-bit lanes, both in the high byte position. The low byte of each 16-bit
  // lane of the register is shifted to the high byte position, whereas the high byte is left untouched for preserving
  // the sign.
  __m512i even_epi16 = _mm512_slli_epi16(a, 8);
  __m512i odd_epi16  = _mm512_and_si512(a, mask_odd_epi8);

  // Scale each input 8-bit value (stored in the high byte of each 16-bit lane) by the scaling factor and take the high
  // 16 bits of the result.
  __m512i p_even = _mm512_mulhi_epi16(even_epi16, sf_epi16);
  __m512i p_odd  = _mm512_mulhi_epi16(odd_epi16, sf_epi16);

  // At this point, the 512-bit registers contain the multiplication result times 128, i.e.,
  //   - The scaling factor is scaled by 2^(15), sf * 2^(15).
  //   - The input value was moved to the high byte (2^8).
  // From the product of both, 2^(23), the high 16 bits are taken, resulting in a scale of 2^7 = 128 on the real value.
  // Rounding to the nearest integer, with halfway cases away from zero, is performed by y = (|x| + 64) >> 7, where the
  // right shift removes the scaling and truncates the result. Finally, the original sign of the value is restored.
  //
  // Since the scaling factor is truncated to 15 fractional bits, results may differ by one when the product is close to
  // the halfway case.
  __m512i p_even_abs       = _mm512_abs_epi16(p_even);
  p_even_abs               = _mm512_adds_epi16(p_even_abs, _mm512_set1_epi16(64));
  p_even_abs               = _mm512_srai_epi16(p_even_abs, 7);
  __m512i   p_even_neg     = _mm512_sub_epi16(_mm512_setzero_si512(), p_even_abs);
  __mmask32 even_sign_mask = _mm512_cmpgt_epi16_mask(_mm512_setzero_si512(), p_even);
  p_even                   = _mm512_mask_blend_epi16(even_sign_mask, p_even_abs, p_even_neg);
  // Keep the low byte.
  p_even = _mm512_and_si512(p_even, mask_even_epi8);

  // Do the same for the odd bytes.
  __m512i p_odd_abs       = _mm512_abs_epi16(p_odd);
  p_odd_abs               = _mm512_adds_epi16(p_odd_abs, _mm512_set1_epi16(64));
  p_odd_abs               = _mm512_srai_epi16(p_odd_abs, 7);
  __m512i   p_odd_neg     = _mm512_sub_epi16(_mm512_setzero_si512(), p_odd_abs);
  __mmask32 odd_sign_mask = _mm512_cmpgt_epi16_mask(_mm512_setzero_si512(), p_odd);
  p_odd                   = _mm512_mask_blend_epi16(odd_sign_mask, p_odd_abs, p_odd_neg);
  // Move to high byte position.
  p_odd = _mm512_slli_epi16(p_odd, 8);

  // Combine even and odd bytes.
  __m512i result = _mm512_xor_si512(p_even, p_odd);

  // Clip: forward original input if its signed magnitude exceeds the maximum.
  __mmask64 mask = _mm512_cmpgt_epi8_mask(a, _mm512_set1_epi8(max));
  result         = _mm512_mask_blend_epi8(mask, result, a);
  mask           = _mm512_cmpgt_epi8_mask(_mm512_set1_epi8(-max), a);
  result         = _mm512_mask_blend_epi8(mask, result, a);

  return result;
}

} // namespace mm512
} // namespace ocudu
