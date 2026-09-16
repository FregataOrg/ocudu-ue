// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief NEON support for LDPC.
///
/// Builds upon \ref simd_support.h and specializes functions and templates for NEON registers.

#pragma once

#include "simd_support.h"
#include "ocudu/support/math/pow2_utils.h"

namespace ocudu {

namespace detail {

template <typename simdWrapper, typename storageType>
simd128_type simd_span<simdWrapper, storageType>::get_at(help_type<simd128_wrapper> /**/, unsigned pos) const
{
  ocudu_assert(pos < view_length, "Index {} out of bound.", pos);
  return vld1q_s8(array_ptr + pos * NEON_SIZE_BYTE);
}

template <typename simdWrapper, typename storageType>
void simd_span<simdWrapper, storageType>::set_at(unsigned pos, simd128_type val)
{
  ocudu_assert(pos < view_length, "Index {} out of bound.", pos);
  vst1q_s8(array_ptr + pos * NEON_SIZE_BYTE, val);
}

} // namespace detail

namespace neon {

using neon_span       = detail::simd_span<detail::simd128_wrapper, int8_t>;
using neon_const_span = detail::simd_span<detail::simd128_wrapper, const int8_t>;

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
inline int8x16_t scale_s8(int8x16_t a, float sf, uint8_t max)
{
  ocudu_assert((sf > 0) && (sf <= 1), "Scaling factor out of range.");
  ocudu_assert(max < 127, "Parameter max out of range.");

  if (sf >= .9999f) {
    return a;
  }

  // Scaling to convert the input scaling factor from floating-point to signed 16-bit integer.
  static constexpr float float_to_int16_scaling = pow2(15);

  // Input scaling factor in signed 16-bit integer form.
  int16_t sf_s16 = static_cast<int16_t>(sf * float_to_int16_scaling);

  // Extend the 8-bit values to 16 bits and scale them by 2^7.
  int16x8_t low_s16  = vshlq_n_s16(vmovl_s8(vget_low_s8(a)), 7);
  int16x8_t high_s16 = vshlq_n_s16(vmovl_s8(vget_high_s8(a)), 7);

  // Scale each value by the scaling factor. The doubling multiplication takes the high 16 bits of twice the product.
  int16x8_t p_low  = vqdmulhq_n_s16(low_s16, sf_s16);
  int16x8_t p_high = vqdmulhq_n_s16(high_s16, sf_s16);

  // At this point, the 128-bit registers contain the multiplication result times 128, i.e.,
  //   - The scaling factor is scaled by 2^(15), sf * 2^(15).
  //   - The input value is scaled by 2^7, and doubled by the multiplication (2^8).
  // From the product of both, 2^(23), the high 16 bits are taken, resulting in a scale of 2^7 = 128 on the real value.
  // Rounding to the nearest integer, with halfway cases away from zero, is performed by y = (|x| + 64) >> 7, which is a
  // rounding right shift of the absolute value. Finally, the original sign of the value is restored.
  //
  // Since the scaling factor is truncated to 15 fractional bits, results may differ by one when the product is close to
  // the halfway case.
  int16x8_t  p_low_abs     = vrshrq_n_s16(vabsq_s16(p_low), 7);
  uint16x8_t low_sign_mask = vcltq_s16(p_low, vdupq_n_s16(0));
  p_low                    = vbslq_s16(low_sign_mask, vnegq_s16(p_low_abs), p_low_abs);

  // Do the same for the high half.
  int16x8_t  p_high_abs     = vrshrq_n_s16(vabsq_s16(p_high), 7);
  uint16x8_t high_sign_mask = vcltq_s16(p_high, vdupq_n_s16(0));
  p_high                    = vbslq_s16(high_sign_mask, vnegq_s16(p_high_abs), p_high_abs);

  // Narrow the results back to 8 bits.
  int8x16_t result = vcombine_s8(vmovn_s16(p_low), vmovn_s16(p_high));

  // Clip: forward original input if its signed magnitude exceeds the maximum.
  uint8x16_t mask = vcgtq_s8(a, vdupq_n_s8(max));
  result          = vbslq_s8(mask, a, result);
  mask            = vcgtq_s8(vdupq_n_s8(-max), a);
  result          = vbslq_s8(mask, a, result);

  return result;
}

} // namespace neon
} // namespace ocudu
