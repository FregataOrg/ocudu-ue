// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/phy/upper/log_likelihood_ratio.h"
#include "ocudu/support/compiler.h"
#include "ocudu/support/math/math_utils.h"
#include <array>
#include <cstdint>
#include <immintrin.h>
#include <limits>
#include <utility>

#ifndef __AVX512F__
#error "Architecture missmatch. Missing avx512f."
#endif // __AVX512F__

#ifndef __AVX512BW__
#error "Architecture missmatch. Missing avx512bw."
#endif // __AVX512BW__

#ifndef __AVX512DQ__
#error "Architecture missmatch. Missing avx512dq."
#endif // __AVX512DQ__

#if defined(__clang__)
#if (__clang_major__ <= 4)
#error "CLANG version must be greater than 4."
#endif
#elif defined(__GNUC__) && (__GNUC__ <= 9)
#error "GCC version must be greater than 9."
#endif

namespace ocudu {

namespace mm512 {

/// Number of symbols processed by each AVX512 iteration of the demodulators.
constexpr unsigned nof_symbols_per_batch = 16;

/// \brief Computes the scaled reciprocal of the noise variances.
///
/// The result is <tt>gain / noise_var</tt>, limited to the largest finite value. Invalid noise variances (zero,
/// negative or NaN) result in zero.
///
/// The result is never infinite, so that zero-valued functions are not turned into NaN when they are scaled.
inline __m512 rcp_noise(__m512 noise_var, float gain)
{
  // _CMP_GT_OQ: compare greater than, ordered (nan is false) and quiet (no exceptions raised).
  __mmask16 mask   = _mm512_cmp_ps_mask(noise_var, _mm512_setzero_ps(), _CMP_GT_OQ);
  __m512    result = _mm512_maskz_div_ps(mask, _mm512_set1_ps(gain), noise_var);
  return _mm512_min_ps(result, _mm512_set1_ps(std::numeric_limits<float>::max()));
}

/// Repeats each of the first eight values of a register twice.
inline __m512 repeat_lo(__m512 value)
{
  return _mm512_permutexvar_ps(_mm512_setr_epi32(0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7), value);
}

/// Repeats each of the last eight values of a register twice.
inline __m512 repeat_hi(__m512 value)
{
  return _mm512_permutexvar_ps(_mm512_setr_epi32(8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15), value);
}

/// \brief Loads up to eight complex symbols as sixteen interleaved real and imaginary parts.
///
/// Missing symbols are set to zero.
inline __m512 load_symbols(const cf_t* symbols, unsigned nof_symbols)
{
  if (nof_symbols >= 8) {
    return _mm512_loadu_ps(reinterpret_cast<const float*>(symbols));
  }
  __mmask16 mask = _cvtu32_mask16((1U << (2 * nof_symbols)) - 1U);
  return _mm512_maskz_loadu_ps(mask, reinterpret_cast<const float*>(symbols));
}

/// Computes absolute values.
inline __m512 abs_ps(__m512 value)
{
  return _mm512_castsi512_ps(
      _mm512_and_si512(_mm512_castps_si512(value), _mm512_set1_epi32(std::numeric_limits<int32_t>::max())));
}

/// Applies the sign of \c sign to \c value. The input \c value must be non-negative.
inline __m512 apply_sign_ps(__m512 value, __m512 sign)
{
  // Ternary logic 0x78 computes A ^ (B & C).
  return _mm512_castsi512_ps(_mm512_ternarylogic_epi32(_mm512_castps_si512(value),
                                                       _mm512_castps_si512(sign),
                                                       _mm512_set1_epi32(std::numeric_limits<int32_t>::min()),
                                                       0x78));
}

/// \brief Selects the values that result in a meaningful log-likelihood ratio.
///
/// A value is selected if its magnitude is greater than \ref near_zero and the corresponding noise variance
/// reciprocal is not zero. NaN values are not selected.
///
/// Scaling the selected values cannot result in NaN, provided that the noise variance reciprocal is finite.
inline __mmask16 valid_mask(__m512 abs_value, __m512 rcp_noise)
{
  __mmask16 rcp_noise_mask = _mm512_cmp_ps_mask(rcp_noise, _mm512_setzero_ps(), _CMP_GT_OQ);
  return _mm512_mask_cmp_ps_mask(rcp_noise_mask, abs_value, _mm512_set1_ps(near_zero), _CMP_GT_OQ);
}

/// \brief Computes interval indices from non-negative values.
///
/// \param[in] abs_value  Input values, they must be non-negative.
/// \param[in] rcp_width  Reciprocal of the interval width.
/// \param[in] max_index  Maximum interval index.
/// \return The 32-bit interval indices <tt>min(floor(abs_value * rcp_width), max_index)</tt>.
/// \remark Infinite or NaN values result in \c max_index.
inline __m512i abs_interval_index(__m512 abs_value, float rcp_width, unsigned max_index)
{
  // The conversion of out-of-range values results in 0x80000000, which is clipped by the unsigned minimum.
  __m512i index = _mm512_cvttps_epi32(_mm512_mul_ps(abs_value, _mm512_set1_ps(rcp_width)));
  return _mm512_min_epu32(index, _mm512_set1_epi32(max_index));
}

/// Loads an eight-entry look-up table into a register.
inline __m512 load_table(const std::array<float, 8>& table)
{
  return _mm512_castps256_ps512(_mm256_loadu_ps(table.data()));
}

/// Loads a sixteen-entry look-up table into a register.
inline __m512 load_table(const std::array<float, 16>& table)
{
  return _mm512_loadu_ps(table.data());
}

/// \brief Evaluates a piecewise linear function of non-negative values.
///
/// \param[in] abs_value  Input values, they must be non-negative.
/// \param[in] index      Interval indices of the values, see \ref abs_interval_index.
/// \param[in] slopes     Slope of each interval, see \ref load_table.
/// \param[in] intercepts Intercept of each interval, see \ref load_table.
/// \return The function values <tt>slopes[index] * abs_value + intercepts[index]</tt>.
inline __m512 interval_function(__m512 abs_value, __m512i index, __m512 slopes, __m512 intercepts)
{
  return _mm512_fmadd_ps(_mm512_permutexvar_ps(index, slopes), abs_value, _mm512_permutexvar_ps(index, intercepts));
}

/// \brief Clips and converts to integer a register of log-likelihood ratios.
///
/// The input values are already scaled so that the quantization step is one. They are rounded to the nearest
/// integer and clipped to the range <tt>[-LLR_MAX, LLR_MAX]</tt>.
///
/// \return The quantized log-likelihood ratios as 32-bit integers.
/// \remark The input values must not be NaN.
inline __m512i quantize_ps(__m512 value)
{
  // Range selection 0b0010 computes the minimum magnitude keeping the sign of the first operand.
  value = _mm512_range_ps(value, _mm512_set1_ps(log_likelihood_ratio::max().to_int()), 0b0010);
  return _mm512_cvtps_epi32(value);
}

/// \brief Clips and converts to integer a register of log-likelihood ratios that may contain NaN.
///
/// Same as \ref quantize_ps, except that NaN values are quantized to zero.
/// \remark With AVX512VBMI, the values resulting from NaN are zero only in their least significant byte, see
/// \ref gather_llr.
inline __m512i quantize_nan_ps(__m512 value)
{
#ifdef __AVX512VBMI__
  // The minimum and maximum propagate NaN values when they are the second operand. The integer conversion of NaN
  // results in 0x80000000, whose least significant byte is zero.
  value = _mm512_min_ps(_mm512_set1_ps(log_likelihood_ratio::max().to_int()), value);
  value = _mm512_max_ps(_mm512_set1_ps(-log_likelihood_ratio::max().to_int()), value);
#else  // __AVX512VBMI__
  __mmask16 ordered = _mm512_cmp_ps_mask(value, value, _CMP_ORD_Q);
  value = _mm512_maskz_range_ps(ordered, value, _mm512_set1_ps(log_likelihood_ratio::max().to_int()), 0b0010);
#endif // __AVX512VBMI__
  return _mm512_cvtps_epi32(value);
}

/// \brief Packs four registers of quantized log-likelihood ratios into a single register of 8-bit values.
///
/// For each 128-bit lane, the result contains four values from each input in the same order as the arguments.
inline __m512i pack_llr(__m512i value_0, __m512i value_1, __m512i value_2, __m512i value_3)
{
  return _mm512_packs_epi16(_mm512_packs_epi32(value_0, value_1), _mm512_packs_epi32(value_2, value_3));
}

#ifdef __AVX512VBMI__
/// \brief Creates the byte index for \ref gather_llr.
///
/// \c Selector maps an output byte position to a pair (source register, 32-bit lane), where the source register is
/// either zero or one. The index of the unused positions is zero.
template <unsigned NofBytes, typename Selector>
constexpr std::array<uint8_t, 64> make_gather_index(Selector&& selector)
{
  std::array<uint8_t, 64> index = {};
  for (unsigned i_byte = 0; i_byte != NofBytes; ++i_byte) {
    std::pair<unsigned, unsigned> source = selector(i_byte);
    index[i_byte]                        = static_cast<uint8_t>(64 * source.first + 4 * source.second);
  }
  return index;
}

/// \brief Gathers quantized log-likelihood ratios from two registers.
///
/// The quantized log-likelihood ratios are stored as 32-bit integers in the range <tt>[-LLR_MAX, LLR_MAX]</tt>,
/// their least significant byte is their 8-bit representation.
///
/// \param[in] value_0 First register with sixteen quantized log-likelihood ratios.
/// \param[in] value_1 Second register with sixteen quantized log-likelihood ratios.
/// \param[in] index   Byte index, see \ref make_gather_index.
/// \return A register with the selected 8-bit log-likelihood ratios.
inline __m512i gather_llr(__m512i value_0, __m512i value_1, const std::array<uint8_t, 64>& index)
{
  return _mm512_permutex2var_epi8(value_0, _mm512_loadu_si512(index.data()), value_1);
}
#endif // __AVX512VBMI__

/// Stores the first \c nof_bytes bytes of a register, up to 64.
inline void store_llr(log_likelihood_ratio* llr, __m512i value, unsigned nof_bytes)
{
  if (nof_bytes == 64) {
    _mm512_storeu_si512(reinterpret_cast<__m512i*>(llr), value);
    return;
  }
  if (nof_bytes == 32) {
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr), _mm512_castsi512_si256(value));
    return;
  }
  if (nof_bytes == 16) {
    _mm_storeu_si128(reinterpret_cast<__m128i*>(llr), _mm512_castsi512_si128(value));
    return;
  }
  _mm512_mask_storeu_epi8(reinterpret_cast<__m512i*>(llr), _cvtu64_mask64((uint64_t(1) << nof_bytes) - 1U), value);
}

/// \brief Demodulates a sequence of symbols using an AVX512 kernel.
///
/// The symbols are processed in batches of \ref nof_symbols_per_batch symbols. For each batch, the noise variances are
/// loaded and their scaled reciprocals are computed with \ref rcp_noise. The function \c kernel is called
/// with the symbols, the reciprocals and the number of valid symbols in the batch, and it must store the resulting
/// log-likelihood ratios.
///
/// The reciprocals are computed one batch in advance: they are on the critical path of the kernels and their latency
/// (dominated by the division) is otherwise not hidden by the out-of-order execution.
template <typename Kernel>
inline void demodulate(log_likelihood_ratio* llr,
                       const cf_t*           symbols,
                       const float*          noise_var,
                       unsigned              nof_symbols,
                       float                 gain,
                       unsigned              bits_per_symbol,
                       Kernel&&              kernel)
{
  unsigned i_symbol     = 0;
  unsigned i_symbol_end = (nof_symbols / nof_symbols_per_batch) * nof_symbols_per_batch;
  if (i_symbol_end != 0) {
    __m512 rcp = rcp_noise(_mm512_loadu_ps(noise_var), gain);
    for (unsigned i_symbol_last = i_symbol_end - nof_symbols_per_batch; i_symbol != i_symbol_last;
         i_symbol += nof_symbols_per_batch) {
      __m512 rcp_next = rcp_noise(_mm512_loadu_ps(noise_var + i_symbol + nof_symbols_per_batch), gain);
      kernel(llr + i_symbol * bits_per_symbol, symbols + i_symbol, rcp, nof_symbols_per_batch);
      rcp = rcp_next;
    }
    kernel(llr + i_symbol * bits_per_symbol, symbols + i_symbol, rcp, nof_symbols_per_batch);
    i_symbol += nof_symbols_per_batch;
  }

  // Process the remainder symbols with masked loads and stores.
  if (i_symbol != nof_symbols) {
    unsigned  nof_remainder = nof_symbols - i_symbol;
    __mmask16 mask          = _cvtu32_mask16((1U << nof_remainder) - 1U);
    kernel(llr + i_symbol * bits_per_symbol,
           symbols + i_symbol,
           rcp_noise(_mm512_maskz_loadu_ps(mask, noise_var + i_symbol), gain),
           nof_remainder);
  }
}

} // namespace mm512
} // namespace ocudu
