// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "demodulation_mapper_qam16.h"
#include "ocudu/phy/upper/log_likelihood_ratio.h"
#include "ocudu/support/math/complex_math_utils.h"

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
static constexpr float RANGE_LIMIT_FLOAT = 20;

// Square root of 1/10.
static constexpr float M_SQRT1_10 = 0x1.43d136p-2F;

#if defined(HAVE_AVX512) || defined(__AVX2__)
// Scaling of the log-likelihood ratios prior to quantization.
static constexpr float LLR_SCALE = log_likelihood_ratio::max().to_int() / RANGE_LIMIT_FLOAT;
#endif // defined(HAVE_AVX512) || defined(__AVX2__)

#ifdef HAVE_AVX512
// Maximum magnitude of the real and imaginary parts considered by the AVX512 implementation. The log-likelihood ratios
// of larger values are clipped regardless of the noise variance.
static constexpr float MAX_ABS_SYMBOL = 1e30F;

/// \brief Computes the scaled log-likelihood ratios of eight 16-QAM symbols.
/// \param[in]  symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in]  rcp_noise Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \param[out] llr_01    Quantized log-likelihood ratios of bits 0 and 1.
/// \param[out] llr_23    Quantized log-likelihood ratios of bits 2 and 3.
OCUDU_FORCE_INLINE static void demod_QAM16_avx512(__m512 symbols, __m512 rcp_noise, __m512i& llr_01, __m512i& llr_23)
{
  // Limiting the magnitude of the symbols keeps the scaled values finite. Then, invalid noise variances (that is, zero
  // reciprocals) do not result in NaN. The minimum propagates NaN symbols, which are not selected by the mask.
  __m512    abs_symbols = _mm512_min_ps(_mm512_set1_ps(MAX_ABS_SYMBOL), mm512::abs_ps(symbols));
  __mmask16 valid       = _mm512_cmp_ps_mask(abs_symbols, _mm512_set1_ps(near_zero), _CMP_GT_OQ);

  // Calculate l_value for bits 0 and 1 from the magnitude, then apply the sign of the symbols.
  __m512    l_value_first = _mm512_mul_ps(_mm512_set1_ps(4.0F * M_SQRT1_10), abs_symbols);
  __mmask16 threshold     = _mm512_cmp_ps_mask(abs_symbols, _mm512_set1_ps(2 * M_SQRT1_10), _CMP_GT_OS);
  __m512    l_value_01    = _mm512_mask_fmsub_ps(l_value_first, threshold, _mm512_set1_ps(2.0F), _mm512_set1_ps(0.8F));
  l_value_01              = mm512::apply_sign_ps(l_value_01, symbols);

  // Calculate l_value for bits 2 and 3.
  __m512 l_value_23 = _mm512_sub_ps(_mm512_set1_ps(0.8F), l_value_first);

  // Scale by the noise variance reciprocal, force zero if the input is near zero, and quantize.
  llr_01 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_01, rcp_noise));
  llr_23 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_23, rcp_noise));
}

/// \brief Demodulates a batch of up to 16 16-QAM symbols.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbol      Input constellation symbols.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal of each symbol.
/// \param[in]  nof_symbols Number of symbols.
OCUDU_FORCE_INLINE static void
demod_QAM16_batch_avx512(log_likelihood_ratio* llr, const cf_t* symbol, __m512 rcp_noise, unsigned nof_symbols)
{
  __m512i llr_01_0, llr_23_0, llr_01_1, llr_23_1;
  demod_QAM16_avx512(
      mm512::load_symbols(symbol, std::min(nof_symbols, 8U)), mm512::repeat_lo(rcp_noise), llr_01_0, llr_23_0);
  demod_QAM16_avx512(
      mm512::load_symbols(symbol + 8, std::max(nof_symbols, 8U) - 8), mm512::repeat_hi(rcp_noise), llr_01_1, llr_23_1);

#ifdef __AVX512VBMI__
  // The output byte i_byte corresponds to symbol i_byte / 4, bit pair (i_byte % 4) / 2 and real or imaginary part
  // i_byte % 2. The first gather selects the first eight symbols and the second gather selects the last eight.
  static constexpr std::array<uint8_t, 64> gather_index = mm512::make_gather_index<64>(
      [](unsigned i_byte) { return std::make_pair((i_byte % 4) / 2, 2 * ((i_byte / 4) % 8) + i_byte % 2); });
  __m512i packed = _mm512_mask_blend_epi8(_cvtu64_mask64(0xffffffff00000000),
                                          mm512::gather_llr(llr_01_0, llr_23_0, gather_index),
                                          mm512::gather_llr(llr_01_1, llr_23_1, gather_index));
#else  // __AVX512VBMI__
  // Each 128-bit lane contains four LLRs (two symbols) per bit pair and per group of eight symbols. Group them by
  // symbol, and then sort the pairs of symbols.
  __m512i packed = mm512::pack_llr(llr_01_0, llr_23_0, llr_01_1, llr_23_1);
  packed         = _mm512_shuffle_epi8(
      packed, _mm512_broadcast_i32x4(_mm_setr_epi8(0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15)));
  packed = _mm512_permutexvar_epi64(_mm512_setr_epi64(0, 2, 4, 6, 1, 3, 5, 7), packed);
#endif // __AVX512VBMI__

  mm512::store_llr(llr, packed, 4 * nof_symbols);
}
#endif // HAVE_AVX512

#ifdef __AVX2__
/// \brief Computes the scaled log-likelihood ratios of four 16-QAM symbols.
/// \param[in]  symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in]  rcp_noise Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \param[out] llr_01    Quantized log-likelihood ratios of bits 0 and 1.
/// \param[out] llr_23    Quantized log-likelihood ratios of bits 2 and 3.
OCUDU_FORCE_INLINE static void demod_QAM16_avx2(__m256 symbols, __m256 rcp_noise, __m256i& llr_01, __m256i& llr_23)
{
  __m256 abs_symbols = mm256::abs_ps(symbols);
  __m256 valid       = mm256::valid_mask(abs_symbols, rcp_noise);

  // Calculate l_value for bits 0 and 1 from the magnitude, then apply the sign of the symbols.
  __m256 l_value_first  = _mm256_mul_ps(_mm256_set1_ps(4.0F * M_SQRT1_10), abs_symbols);
  __m256 l_value_second = _mm256_sub_ps(_mm256_add_ps(l_value_first, l_value_first), _mm256_set1_ps(0.8F));
  __m256 threshold      = _mm256_cmp_ps(abs_symbols, _mm256_set1_ps(2 * M_SQRT1_10), _CMP_GT_OS);
  __m256 l_value_01     = _mm256_blendv_ps(l_value_first, l_value_second, threshold);
  l_value_01            = mm256::apply_sign_ps(l_value_01, symbols);

  // Calculate l_value for bits 2 and 3.
  __m256 l_value_23 = _mm256_sub_ps(_mm256_set1_ps(0.8F), l_value_first);

  // Scale by the noise variance reciprocal, force zero if the input is near zero, and quantize.
  llr_01 = mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_01, rcp_noise)));
  llr_23 = mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_23, rcp_noise)));
}

/// \brief Demodulates a batch of eight 16-QAM symbols.
/// \param[out] llr       Resultant log-likelihood ratios.
/// \param[in]  symbol    Input constellation symbols.
/// \param[in]  noise_var Noise variance of each symbol.
OCUDU_FORCE_INLINE static void
demod_QAM16_batch_avx2(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  __m256  rcp_noise = mm256::rcp_noise(_mm256_loadu_ps(noise_var), LLR_SCALE);
  __m256i llr_01_0, llr_23_0, llr_01_1, llr_23_1;
  demod_QAM16_avx2(mm256::load_symbols(symbol), mm256::repeat_lo(rcp_noise), llr_01_0, llr_23_0);
  demod_QAM16_avx2(mm256::load_symbols(symbol + 4), mm256::repeat_hi(rcp_noise), llr_01_1, llr_23_1);

  // Each 128-bit lane contains four LLRs (two symbols) per bit pair and per group of four symbols. Group them by
  // symbol, and then sort the pairs of symbols.
  __m256i llr_i8 = mm256::pack_llr(llr_01_0, llr_23_0, llr_01_1, llr_23_1);
  llr_i8         = _mm256_shuffle_epi8(
      llr_i8,
      _mm256_setr_epi8(
          0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15, 0, 1, 4, 5, 2, 3, 6, 7, 8, 9, 12, 13, 10, 11, 14, 15));
  llr_i8 = _mm256_permute4x64_epi64(llr_i8, _MM_SHUFFLE(3, 1, 2, 0));
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr), llr_i8);
}
#endif // __AVX2__

#ifdef __ARM_NEON
static void demod_QAM16_neon(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  // Load symbols.
  float32x4_t symbols_0 = vld1q_f32(reinterpret_cast<const float*>(symbol + 0));
  float32x4_t symbols_1 = vld1q_f32(reinterpret_cast<const float*>(symbol + 2));

  float32x4_t abs_symbols_0 = neon::abs_f32(symbols_0);
  float32x4_t abs_symbols_1 = neon::abs_f32(symbols_1);

  // Load noise.
  float32x4_t noise_0 = vld1q_f32(noise_var);

  // Take the reciprocal of the noise variance.
  float32x4_t rcp_noise_0 = neon::safe_div(vdupq_n_f32(1.0f), noise_0);

  // Repeat noise values for real and imaginary parts.
  float32x4x2_t noise_rep    = vzipq_f32(rcp_noise_0, rcp_noise_0);
  float32x4_t   rcp_noise_0_ = noise_rep.val[0];
  float32x4_t   rcp_noise_1_ = noise_rep.val[1];

  // Calculate l_value for bits 0 and 1.
  float32x4_t GAIN_FIRST         = vdupq_n_f32(4.0F * M_SQRT1_10);
  float32x4_t GAIN_LARGE         = vdupq_n_f32(2.0F);
  float32x4_t CONST_0_8          = vdupq_n_f32(0.8F);
  float32x4_t l_value_01_first_0 = vmulq_f32(GAIN_FIRST, symbols_0);
  float32x4_t l_value_01_first_1 = vmulq_f32(GAIN_FIRST, symbols_1);
  float32x4_t l_value_01_second_0 =
      vsubq_f32(vmulq_f32(GAIN_LARGE, l_value_01_first_0), neon::copysign_f32(CONST_0_8, symbols_0));
  float32x4_t l_value_01_second_1 =
      vsubq_f32(vmulq_f32(GAIN_LARGE, l_value_01_first_1), neon::copysign_f32(CONST_0_8, symbols_1));

  // Calculate threshold mask.
  float32x4_t THRESHOLD_ABS    = vdupq_n_f32(2 * M_SQRT1_10);
  uint32x4_t  threshold_mask_0 = vcgtq_f32(abs_symbols_0, THRESHOLD_ABS);
  uint32x4_t  threshold_mask_1 = vcgtq_f32(abs_symbols_1, THRESHOLD_ABS);

  // Select l_value for bits 0 and 1.
  float32x4_t l_value_01_0 = vbslq_f32(threshold_mask_0, l_value_01_second_0, l_value_01_first_0);
  float32x4_t l_value_01_1 = vbslq_f32(threshold_mask_1, l_value_01_second_1, l_value_01_first_1);

  // Calculate l_value for bits 2 and 3.
  float32x4_t l_value_23_0 = vsubq_f32(CONST_0_8, neon::abs_f32(l_value_01_first_0));
  float32x4_t l_value_23_1 = vsubq_f32(CONST_0_8, neon::abs_f32(l_value_01_first_1));

  // Multiply by noise reciprocal.
  l_value_01_0 = vmulq_f32(l_value_01_0, rcp_noise_0_);
  l_value_01_1 = vmulq_f32(l_value_01_1, rcp_noise_1_);
  l_value_23_0 = vmulq_f32(l_value_23_0, rcp_noise_0_);
  l_value_23_1 = vmulq_f32(l_value_23_1, rcp_noise_1_);

  float32x4_t threshold = vdupq_n_f32(near_zero);
  float32x4_t zero      = vdupq_n_f32(0.0f);
  l_value_01_0          = vbslq_f32(vcgeq_f32(abs_symbols_0, threshold), l_value_01_0, zero);
  l_value_01_1          = vbslq_f32(vcgeq_f32(abs_symbols_1, threshold), l_value_01_1, zero);
  l_value_23_0          = vbslq_f32(vcgeq_f32(abs_symbols_0, threshold), l_value_23_0, zero);
  l_value_23_1          = vbslq_f32(vcgeq_f32(abs_symbols_1, threshold), l_value_23_1, zero);

  // Re-collocate values.
  float32x4_t l_value_0 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_01_0), vreinterpretq_u64_f32(l_value_23_0)));
  float32x4_t l_value_1 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_01_0), vreinterpretq_u64_f32(l_value_23_0)));
  float32x4_t l_value_2 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_01_1), vreinterpretq_u64_f32(l_value_23_1)));
  float32x4_t l_value_3 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_01_1), vreinterpretq_u64_f32(l_value_23_1)));

  // Store result.
  vst1q_s8(reinterpret_cast<int8_t*>(llr),
           neon::quantize_f32(l_value_0, l_value_1, l_value_2, l_value_3, RANGE_LIMIT_FLOAT));
}
#endif // __ARM_NEON

static log_likelihood_ratio demod_16QAM_symbol_01(float x, float noise_var)
{
  // Note: "noise_var > 0" is false also when "noise_var" is NaN.
  if (!(noise_var > 0)) {
    return log_likelihood_ratio(0);
  }

  float l_value = 4 * M_SQRT1_10 * x;
  if (std::abs(x) > 2 * M_SQRT1_10) {
    l_value = 2 * l_value - std::copysign(0.8F, x);
  }

  l_value /= noise_var;
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_16QAM_symbol_23(float x, float noise_var)
{
  // Note: "noise_var > 0" is false also when "noise_var" is NaN.
  if (!(noise_var > 0)) {
    return log_likelihood_ratio(0);
  }

  float l_value = 0.8F - 4 * M_SQRT1_10 * std::abs(x);
  l_value /= noise_var;

  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

void ocudu::demodulate_soft_QAM16(span<log_likelihood_ratio> llrs,
                                  span<const cf_t>           symbols,
                                  span<const float>          noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), LLR_SCALE, 4, demod_QAM16_batch_avx512);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 8 symbols, including the remainder.
  mm256::demodulate<8, 4>(llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_QAM16_batch_avx2);
  return;
#endif // __AVX2__

  const cf_t*           symbols_it   = symbols.begin();
  const float*          noise_it     = noise_vars.begin();
  log_likelihood_ratio* llr_it       = llrs.begin();
  std::size_t           symbol_index = 0;

#ifdef __ARM_NEON
  // For NEON, it generates 16 LLRs simultaneously. The input is read in batches of 4 symbols.
  for (std::size_t symbol_index_end = (symbols.size() / 4) * 4; symbol_index != symbol_index_end; symbol_index += 4) {
    demod_QAM16_neon(llr_it, symbols_it, noise_it);

    llr_it += 16;
    symbols_it += 4;
    noise_it += 4;
  }
#endif // __ARM_NEON

  for (std::size_t symbol_index_end = symbols.size(); symbol_index != symbol_index_end; ++symbol_index) {
    //  Set all LLR to zero if the symbol is near zero.
    if (is_near_zero(*symbols_it)) {
      for (unsigned i_bit = 0; i_bit != 4; ++i_bit) {
        *llr_it++ = 0;
      }
      ++symbols_it;
      ++noise_it;
      continue;
    }

    *(llr_it++) = demod_16QAM_symbol_01(std::real(*symbols_it), *noise_it);
    *(llr_it++) = demod_16QAM_symbol_01(std::imag(*symbols_it), *noise_it);
    *(llr_it++) = demod_16QAM_symbol_23(std::real(*symbols_it), *noise_it);
    *(llr_it++) = demod_16QAM_symbol_23(std::imag(*symbols_it), *noise_it);
    ++symbols_it;
    ++noise_it;
  }
}
