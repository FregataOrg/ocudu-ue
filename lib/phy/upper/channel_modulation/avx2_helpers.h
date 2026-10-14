// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/phy/upper/log_likelihood_ratio.h"
#include "ocudu/support/compiler.h"
#include "ocudu/support/math/math_utils.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <immintrin.h>
#include <limits>

namespace ocudu {

namespace mm256 {

/// \brief Computes the scaled reciprocal of the noise variances.
///
/// The result is <tt>gain / noise_var</tt>, limited to the largest finite value. Invalid noise variances (zero,
/// negative or NaN) result in zero.
///
/// The result is never infinite, so that zero-valued functions are not turned into NaN when they are scaled.
inline __m256 rcp_noise(__m256 noise_var, float gain)
{
  // _CMP_GT_OQ: compare greater than, ordered (nan is false) and quiet (no exceptions raised).
  __m256 mask   = _mm256_cmp_ps(noise_var, _mm256_setzero_ps(), _CMP_GT_OQ);
  __m256 result = _mm256_and_ps(mask, _mm256_div_ps(_mm256_set1_ps(gain), noise_var));
  return _mm256_min_ps(result, _mm256_set1_ps(std::numeric_limits<float>::max()));
}

/// Repeats each of the first four values of a register twice.
inline __m256 repeat_lo(__m256 value)
{
  return _mm256_permutevar8x32_ps(value, _mm256_setr_epi32(0, 0, 1, 1, 2, 2, 3, 3));
}

/// Repeats each of the last four values of a register twice.
inline __m256 repeat_hi(__m256 value)
{
  return _mm256_permutevar8x32_ps(value, _mm256_setr_epi32(4, 4, 5, 5, 6, 6, 7, 7));
}

/// Loads four complex symbols as eight interleaved real and imaginary parts.
inline __m256 load_symbols(const cf_t* symbols)
{
  return _mm256_loadu_ps(reinterpret_cast<const float*>(symbols));
}

/// Computes absolute values.
inline __m256 abs_ps(__m256 value)
{
  return _mm256_andnot_ps(_mm256_set1_ps(-0.0F), value);
}

/// Applies the sign of \c sign to \c value. The input \c value must be non-negative.
inline __m256 apply_sign_ps(__m256 value, __m256 sign)
{
  return _mm256_xor_ps(value, _mm256_and_ps(sign, _mm256_set1_ps(-0.0F)));
}

/// \brief Selects the values that result in a meaningful log-likelihood ratio.
///
/// A value is selected if its magnitude is greater than \ref near_zero and the corresponding noise variance
/// reciprocal is not zero. NaN values are not selected.
///
/// Scaling the selected values cannot result in NaN, provided that the noise variance reciprocal is finite.
inline __m256 valid_mask(__m256 abs_value, __m256 rcp_noise)
{
  return _mm256_and_ps(_mm256_cmp_ps(rcp_noise, _mm256_setzero_ps(), _CMP_GT_OQ),
                       _mm256_cmp_ps(abs_value, _mm256_set1_ps(near_zero), _CMP_GT_OQ));
}

/// \brief Computes interval indices from non-negative values.
///
/// \param[in] abs_value  Input values, they must be non-negative.
/// \param[in] rcp_width  Reciprocal of the interval width.
/// \param[in] max_index  Maximum interval index.
/// \return The 32-bit interval indices <tt>min(floor(abs_value * rcp_width), max_index)</tt>.
/// \remark Infinite or NaN values result in \c max_index.
inline __m256i abs_interval_index(__m256 abs_value, float rcp_width, unsigned max_index)
{
  // The conversion of out-of-range values results in 0x80000000, which is clipped by the unsigned minimum.
  __m256i index = _mm256_cvttps_epi32(_mm256_mul_ps(abs_value, _mm256_set1_ps(rcp_width)));
  return _mm256_min_epu32(index, _mm256_set1_epi32(max_index));
}

/// Loads an eight-entry look-up table into a register.
inline __m256 load_table(const std::array<float, 8>& table)
{
  return _mm256_loadu_ps(table.data());
}

/// \brief Evaluates a piecewise linear function of non-negative values.
///
/// \param[in] abs_value  Input values, they must be non-negative.
/// \param[in] index      Interval indices of the values, see \ref abs_interval_index.
/// \param[in] slopes     Slope of each interval, see \ref load_table.
/// \param[in] intercepts Intercept of each interval, see \ref load_table.
/// \return The function values <tt>slopes[index] * abs_value + intercepts[index]</tt>.
inline __m256 interval_function(__m256 abs_value, __m256i index, __m256 slopes, __m256 intercepts)
{
  __m256 slope     = _mm256_permutevar8x32_ps(slopes, index);
  __m256 intercept = _mm256_permutevar8x32_ps(intercepts, index);
#ifdef __FMA__
  return _mm256_fmadd_ps(slope, abs_value, intercept);
#else  // __FMA__
  return _mm256_add_ps(_mm256_mul_ps(slope, abs_value), intercept);
#endif // __FMA__
}

/// Sixteen-entry look-up table, stored in two registers.
struct table16 {
  /// Lower eight entries.
  __m256 lower;
  /// Upper eight entries.
  __m256 upper;
};

/// Loads a sixteen-entry look-up table into two registers.
inline table16 load_table(const std::array<float, 16>& table)
{
  return {_mm256_loadu_ps(table.data()), _mm256_loadu_ps(table.data() + 8)};
}

/// \brief Selects the interval indices that belong to the upper half of a sixteen-entry look-up table.
///
/// \param[in] index Interval indices, they must not be greater than fifteen.
/// \return A mask whose sign bit is set for the indices greater than seven, see \ref interval_function.
inline __m256 upper_index_mask(__m256i index)
{
  return _mm256_castsi256_ps(_mm256_slli_epi32(index, 28));
}

/// \brief Evaluates a piecewise linear function of non-negative values with up to sixteen intervals.
///
/// \param[in] abs_value  Input values, they must be non-negative.
/// \param[in] index      Interval indices of the values, see \ref abs_interval_index.
/// \param[in] upper      Selection of the indices greater than seven, see \ref upper_index_mask.
/// \param[in] slopes     Slope of each interval, see \ref load_table.
/// \param[in] intercepts Intercept of each interval, see \ref load_table.
/// \return The function values <tt>slopes[index] * abs_value + intercepts[index]</tt>.
inline __m256
interval_function(__m256 abs_value, __m256i index, __m256 upper, const table16& slopes, const table16& intercepts)
{
  // The permutations use the three least significant bits of the indices.
  __m256 lower_value = interval_function(abs_value, index, slopes.lower, intercepts.lower);
  __m256 upper_value = interval_function(abs_value, index, slopes.upper, intercepts.upper);
  return _mm256_blendv_ps(lower_value, upper_value, upper);
}

/// \brief Converts to integer a register of log-likelihood ratios.
///
/// The input values are already scaled so that the quantization step is one. They are rounded to the nearest
/// integer. The clipping to the range <tt>[-LLR_MAX, LLR_MAX]</tt> is completed by \ref pack_llr.
///
/// \return The rounded log-likelihood ratios as 32-bit integers.
/// \remark The input values must not be NaN.
inline __m256i quantize_ps(__m256 value)
{
  // The conversion of large values results in 0x80000000, which saturates to the most negative 8-bit value. Values
  // are limited to avoid the conversion of large positive values.
  value = _mm256_min_ps(value, _mm256_set1_ps(0x1p30F));
  return _mm256_cvtps_epi32(value);
}

/// \brief Clips and converts to integer a register of log-likelihood ratios that may contain NaN.
///
/// Same as \ref quantize_ps, except that NaN values are quantized to zero.
inline __m256i quantize_nan_ps(__m256 value)
{
  return quantize_ps(_mm256_and_ps(value, _mm256_cmp_ps(value, value, _CMP_ORD_Q)));
}

/// \brief Packs four registers of quantized log-likelihood ratios into a single register of 8-bit values.
///
/// The values are clipped to the range <tt>[-LLR_MAX, LLR_MAX]</tt>. For each 128-bit lane, the result contains four
/// values from each input in the same order as the arguments.
inline __m256i pack_llr(__m256i value_0, __m256i value_1, __m256i value_2, __m256i value_3)
{
  // Pack with saturation and clip.
  __m256i packed = _mm256_packs_epi16(_mm256_packs_epi32(value_0, value_1), _mm256_packs_epi32(value_2, value_3));
  packed         = _mm256_min_epi8(packed, _mm256_set1_epi8(log_likelihood_ratio::max().to_value_type()));
  return _mm256_max_epi8(packed, _mm256_set1_epi8(log_likelihood_ratio::min().to_value_type()));
}

/// \brief Demodulates a sequence of symbols using an AVX2 kernel.
///
/// The function \c kernel demodulates a batch of \c BatchSize symbols. It is called with pointers to the
/// log-likelihood ratios, the symbols and the noise variances of the batch.
///
/// The remainder symbols are copied to a zero-padded batch, which is processed by the same kernel. Thus, the remainder
/// symbols are demodulated in the same manner as the rest. The zero-valued padding symbols and noise variances
/// result in zero-valued log-likelihood ratios, which are discarded.
template <unsigned BatchSize, unsigned BitsPerSymbol, typename Kernel>
inline void demodulate(log_likelihood_ratio* llr,
                       const cf_t*           symbols,
                       const float*          noise_var,
                       unsigned              nof_symbols,
                       Kernel&&              kernel)
{
  unsigned i_symbol = 0;
  for (unsigned i_symbol_end = (nof_symbols / BatchSize) * BatchSize; i_symbol != i_symbol_end; i_symbol += BatchSize) {
    kernel(llr + i_symbol * BitsPerSymbol, symbols + i_symbol, noise_var + i_symbol);
  }

  // Process the remainder symbols.
  if (i_symbol != nof_symbols) {
    unsigned                                                    nof_remainder = nof_symbols - i_symbol;
    std::array<cf_t, BatchSize>                                 symbols_buffer;
    std::array<float, BatchSize>                                noise_var_buffer;
    std::array<log_likelihood_ratio, BatchSize * BitsPerSymbol> llr_buffer;
    std::fill(std::copy_n(symbols + i_symbol, nof_remainder, symbols_buffer.begin()), symbols_buffer.end(), cf_t());
    std::fill(std::copy_n(noise_var + i_symbol, nof_remainder, noise_var_buffer.begin()), noise_var_buffer.end(), 0.0F);
    kernel(llr_buffer.data(), symbols_buffer.data(), noise_var_buffer.data());
    std::copy_n(llr_buffer.begin(), nof_remainder * BitsPerSymbol, llr + i_symbol * BitsPerSymbol);
  }
}

} // namespace mm256
} // namespace ocudu
