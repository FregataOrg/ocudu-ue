// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "demodulation_mapper_qpsk.h"
#include <cmath>

#if defined(__AVX512F__) && defined(__AVX512BW__) && defined(__AVX512DQ__) &&                                          \
    ((defined(__clang__) && (__clang_major__ > 4)) || (defined(__GNUC__) && (__GNUC__ > 9)))
#define HAVE_AVX512
#include "avx512_helpers.h"
#endif

#ifdef __AVX2__
#include "avx2_helpers.h"
#endif // __AVX2__

#ifdef __ARM_NEON
#include "neon_helpers.h"
#endif // __ARM_NEON

using namespace ocudu;

// Maximum (absolute) value considered for quantization. Larger values will be clipped.
static constexpr float RANGE_LIMIT_FLOAT = 24;

#if defined(HAVE_AVX512) || defined(__AVX2__)
// Gain of the log-likelihood ratios, including the scaling prior to quantization.
static constexpr float LLR_GAIN = 2.0F * M_SQRT2f32 * log_likelihood_ratio::max().to_int() / RANGE_LIMIT_FLOAT;
#endif // defined(HAVE_AVX512) || defined(__AVX2__)

#ifdef HAVE_AVX512
/// \brief Computes the quantized log-likelihood ratios of eight QPSK symbols.
/// \param[in] symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in] rcp_noise Noise variance reciprocal corresponding to each value of \c symbols, including the gain and
///                      the quantization scaling.
OCUDU_FORCE_INLINE static __m512i demod_QPSK_avx512(__m512 symbols, __m512 rcp_noise)
{
  // NaN symbols and infinite symbols with invalid noise variance result in NaN, which is quantized to zero.
  return mm512::quantize_nan_ps(_mm512_mul_ps(symbols, rcp_noise));
}

/// \brief Demodulates a batch of up to 16 QPSK symbols.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbol      Input constellation symbols.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal of each symbol.
/// \param[in]  nof_symbols Number of symbols.
OCUDU_FORCE_INLINE static void
demod_QPSK_batch_avx512(log_likelihood_ratio* llr, const cf_t* symbol, __m512 rcp_noise, unsigned nof_symbols)
{
  __m512i llr_0 =
      demod_QPSK_avx512(mm512::load_symbols(symbol, std::min(nof_symbols, 8U)), mm512::repeat_lo(rcp_noise));
  __m512i llr_1 =
      demod_QPSK_avx512(mm512::load_symbols(symbol + 8, std::max(nof_symbols, 8U) - 8), mm512::repeat_hi(rcp_noise));

#ifdef __AVX512VBMI__
  // The output byte i_byte corresponds to symbol i_byte / 2 and real or imaginary part i_byte % 2.
  static constexpr std::array<uint8_t, 64> gather_index =
      mm512::make_gather_index<32>([](unsigned i_byte) { return std::make_pair(i_byte / 16, i_byte % 16); });
  __m512i packed = mm512::gather_llr(llr_0, llr_1, gather_index);
#else  // __AVX512VBMI__
  // Each 128-bit lane contains four LLRs of each input register, sort them.
  __m512i packed = mm512::pack_llr(llr_0, llr_1, llr_0, llr_1);
  packed = _mm512_permutexvar_epi32(_mm512_setr_epi32(0, 4, 8, 12, 1, 5, 9, 13, 2, 6, 10, 14, 3, 7, 11, 15), packed);
#endif // __AVX512VBMI__

  mm512::store_llr(llr, packed, 2 * nof_symbols);
}
#endif // HAVE_AVX512

#ifdef __AVX2__
/// \brief Demodulates a batch of sixteen QPSK symbols.
/// \param[out] llr       Resultant log-likelihood ratios.
/// \param[in]  symbol    Input constellation symbols.
/// \param[in]  noise_var Noise variance of each symbol.
OCUDU_FORCE_INLINE static void
demod_QPSK_batch_avx2(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  __m256 rcp_noise_0 = mm256::rcp_noise(_mm256_loadu_ps(noise_var), LLR_GAIN);
  __m256 rcp_noise_1 = mm256::rcp_noise(_mm256_loadu_ps(noise_var + 8), LLR_GAIN);

  // NaN symbols and infinite symbols with invalid noise variance result in NaN, which is quantized to zero.
  __m256i llr_0 = mm256::quantize_nan_ps(_mm256_mul_ps(mm256::load_symbols(symbol), mm256::repeat_lo(rcp_noise_0)));
  __m256i llr_1 = mm256::quantize_nan_ps(_mm256_mul_ps(mm256::load_symbols(symbol + 4), mm256::repeat_hi(rcp_noise_0)));
  __m256i llr_2 = mm256::quantize_nan_ps(_mm256_mul_ps(mm256::load_symbols(symbol + 8), mm256::repeat_lo(rcp_noise_1)));
  __m256i llr_3 =
      mm256::quantize_nan_ps(_mm256_mul_ps(mm256::load_symbols(symbol + 12), mm256::repeat_hi(rcp_noise_1)));

  // Each 128-bit lane contains four LLRs of each input register, sort them.
  __m256i llr_i8 = mm256::pack_llr(llr_0, llr_1, llr_2, llr_3);
  llr_i8         = _mm256_permutevar8x32_epi32(llr_i8, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr), llr_i8);
}
#endif // __AVX2__

#ifdef __ARM_NEON

static void demod_QPSK_neon(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  // Load symbols.
  float32x4_t symbols_0 = vld1q_f32(reinterpret_cast<const float*>(symbol + 0));
  float32x4_t symbols_1 = vld1q_f32(reinterpret_cast<const float*>(symbol + 2));
  float32x4_t symbols_2 = vld1q_f32(reinterpret_cast<const float*>(symbol + 4));
  float32x4_t symbols_3 = vld1q_f32(reinterpret_cast<const float*>(symbol + 6));

  // Load noise.
  float32x4_t noise_0 = vld1q_f32(noise_var + 0);
  float32x4_t noise_1 = vld1q_f32(noise_var + 4);

  // Compute noise inverses.
  float32x4_t rcp_noise_0 = neon::safe_div(vdupq_n_f32(1), noise_0);
  float32x4_t rcp_noise_1 = neon::safe_div(vdupq_n_f32(1), noise_1);

  // Repeat noise values for real and imaginary parts.
  float32x4x2_t noise_rep_0 = vzipq_f32(rcp_noise_0, rcp_noise_0);
  float32x4x2_t noise_rep_1 = vzipq_f32(rcp_noise_1, rcp_noise_1);
  // float32x4_t   rcp_noise_0_ = noise_rep_0.val[0];
  // float32x4_t   rcp_noise_1_ = noise_rep_0.val[1];
  // float32x4_t   rcp_noise_2_ = noise_rep_1.val[0];
  // float32x4_t   rcp_noise_3_ = noise_rep_1.val[1];

  // Calculate l_value.
  float32x4_t GAIN      = vdupq_n_f32(2.0F * M_SQRT2f32);
  float32x4_t l_value_0 = vmulq_f32(vmulq_f32(GAIN, symbols_0), noise_rep_0.val[0]);
  float32x4_t l_value_1 = vmulq_f32(vmulq_f32(GAIN, symbols_1), noise_rep_0.val[1]);
  float32x4_t l_value_2 = vmulq_f32(vmulq_f32(GAIN, symbols_2), noise_rep_1.val[0]);
  float32x4_t l_value_3 = vmulq_f32(vmulq_f32(GAIN, symbols_3), noise_rep_1.val[1]);

  // Store result.
  vst1q_s8(reinterpret_cast<int8_t*>(llr),
           neon::quantize_f32(l_value_0, l_value_1, l_value_2, l_value_3, RANGE_LIMIT_FLOAT));
}

#endif // __ARM_NEON

static log_likelihood_ratio demod_QPSK_symbol(float x, float noise_var)
{
  // Note: "noise_var > 0" is false also when "noise_var" is NaN.
  if (!(noise_var > 0)) {
    return log_likelihood_ratio(0);
  }
  float l_value = 2.0F * M_SQRT2f32 * x / noise_var;
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

void ocudu::demodulate_soft_QPSK(span<log_likelihood_ratio> llrs,
                                 span<const cf_t>           symbols,
                                 span<const float>          noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), LLR_GAIN, 2, demod_QPSK_batch_avx512);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm256::demodulate<16, 2>(llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_QPSK_batch_avx2);
  return;
#endif // __AVX2__

  const cf_t*           symbols_it   = symbols.begin();
  const float*          noise_it     = noise_vars.begin();
  log_likelihood_ratio* llr_it       = llrs.begin();
  std::size_t           symbol_index = 0;

#ifdef __ARM_NEON
  // For NEON, it generates 16 LLRs simultaneously. The input is read in batches of 8 symbols.
  for (std::size_t symbol_index_end = (symbols.size() / 8) * 8; symbol_index != symbol_index_end; symbol_index += 8) {
    demod_QPSK_neon(llr_it, symbols_it, noise_it);

    llr_it += 16;
    symbols_it += 8;
    noise_it += 8;
  }
#endif // __ARM_NEON

  // Process remainder symbols with the generic algorithm.
  for (std::size_t symbol_index_end = symbols.size(); symbol_index != symbol_index_end; ++symbol_index) {
    cf_t this_symbol = *symbols_it++;
    *llr_it++        = demod_QPSK_symbol(std::real(this_symbol), *noise_it);
    *llr_it++        = demod_QPSK_symbol(std::imag(this_symbol), *noise_it);
    ++noise_it;
  }
}
