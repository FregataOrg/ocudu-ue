// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "demodulation_mapper_qam256.h"
#include "demodulation_mapper_intervals.h"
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

// Square root of 1/170.
static constexpr float M_SQRT1_170 = 0x1.3a261cp-4F;

// Maximum (absolute) value considered for quantization. Larger values will be clipped.
static constexpr float RANGE_LIMIT_FLOAT = 20;

static constexpr float                               INTERVAL_WIDTH_01 = 2 * M_SQRT1_170;
static constexpr unsigned                            NOF_INTERVALS_01  = 16;
static constexpr std::array<float, NOF_INTERVALS_01> SLOPE_01          = {32 * M_SQRT1_170,
                                                                          28 * M_SQRT1_170,
                                                                          24 * M_SQRT1_170,
                                                                          20 * M_SQRT1_170,
                                                                          16 * M_SQRT1_170,
                                                                          12 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          12 * M_SQRT1_170,
                                                                          16 * M_SQRT1_170,
                                                                          20 * M_SQRT1_170,
                                                                          24 * M_SQRT1_170,
                                                                          28 * M_SQRT1_170,
                                                                          32 * M_SQRT1_170};
static constexpr std::array<float, NOF_INTERVALS_01> INTERCEPT_01      = {112.0F / 85,
                                                                          84.0F / 85,
                                                                          60.0F / 85,
                                                                          40.0F / 85,
                                                                          24.0F / 85,
                                                                          12.0F / 85,
                                                                          4.0F / 85,
                                                                          0.0F,
                                                                          0.0F,
                                                                          -4.0F / 85,
                                                                          -12.0F / 85,
                                                                          -24.0F / 85,
                                                                          -40.0F / 85,
                                                                          -60.0F / 85,
                                                                          -84.0F / 85,
                                                                          -112.0F / 85};
static constexpr float                               INTERVAL_WIDTH_23 = 2 * M_SQRT1_170;
static constexpr unsigned                            NOF_INTERVALS_23  = 16;
static constexpr std::array<float, NOF_INTERVALS_23> SLOPE_23          = {16 * M_SQRT1_170,
                                                                          12 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          12 * M_SQRT1_170,
                                                                          16 * M_SQRT1_170,
                                                                          -16 * M_SQRT1_170,
                                                                          -12 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170,
                                                                          -12 * M_SQRT1_170,
                                                                          -16 * M_SQRT1_170};
static constexpr std::array<float, NOF_INTERVALS_23> INTERCEPT_23      = {88.0F / 85,
                                                                          60.0F / 85,
                                                                          36.0F / 85,
                                                                          16.0F / 85,
                                                                          16.0F / 85,
                                                                          28.0F / 85,
                                                                          36.0F / 85,
                                                                          40.0F / 85,
                                                                          40.0F / 85,
                                                                          36.0F / 85,
                                                                          28.0F / 85,
                                                                          16.0F / 85,
                                                                          16.0F / 85,
                                                                          36.0F / 85,
                                                                          60.0F / 85,
                                                                          88.0F / 85};
static constexpr float                               INTERVAL_WIDTH_45 = 2 * M_SQRT1_170;
static constexpr unsigned                            NOF_INTERVALS_45  = 16;
static constexpr std::array<float, NOF_INTERVALS_45> SLOPE_45          = {8 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          8 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          -8 * M_SQRT1_170};
static constexpr std::array<float, NOF_INTERVALS_45> INTERCEPT_45      = {52.0F / 85,
                                                                          24.0F / 85,
                                                                          24.0F / 85,
                                                                          44.0F / 85,
                                                                          -20.0F / 85,
                                                                          -8.0F / 85,
                                                                          -8.0F / 85,
                                                                          -12.0F / 85,
                                                                          -12.0F / 85,
                                                                          -8.0F / 85,
                                                                          -8.0F / 85,
                                                                          -20.0F / 85,
                                                                          44.0F / 85,
                                                                          24.0F / 85,
                                                                          24.0F / 85,
                                                                          52.0F / 85};
static constexpr float                               INTERVAL_WIDTH_67 = 4 * M_SQRT1_170;
static constexpr unsigned                            NOF_INTERVALS_67  = 8;
static constexpr std::array<float, NOF_INTERVALS_67> SLOPE_67          = {4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170,
                                                                          4 * M_SQRT1_170,
                                                                          -4 * M_SQRT1_170};
static constexpr std::array<float, NOF_INTERVALS_67> INTERCEPT_67 =
    {28.0F / 85, -20.0F / 85, 12.0F / 85, -4.0F / 85, -4.0F / 85, 12.0F / 85, -20.0F / 85, 28.0F / 85};

#if defined(HAVE_AVX512) || defined(__AVX2__)
// The functions above are odd (bits 0 and 1) or even (the other bits). The AVX512 and AVX2 implementations evaluate
// them on the magnitude of the real and imaginary parts, using the positive half of the tables with a common interval
// width of 2/sqrt(170).
static constexpr std::array<float, 8> ABS_SLOPE_01 = {4 * M_SQRT1_170,
                                                      8 * M_SQRT1_170,
                                                      12 * M_SQRT1_170,
                                                      16 * M_SQRT1_170,
                                                      20 * M_SQRT1_170,
                                                      24 * M_SQRT1_170,
                                                      28 * M_SQRT1_170,
                                                      32 * M_SQRT1_170};
static constexpr std::array<float, 8> ABS_INTERCEPT_01 =
    {0.0F, -4.0F / 85, -12.0F / 85, -24.0F / 85, -40.0F / 85, -60.0F / 85, -84.0F / 85, -112.0F / 85};
static constexpr std::array<float, 8> ABS_SLOPE_23 = {-16 * M_SQRT1_170,
                                                      -12 * M_SQRT1_170,
                                                      -8 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -8 * M_SQRT1_170,
                                                      -12 * M_SQRT1_170,
                                                      -16 * M_SQRT1_170};
static constexpr std::array<float, 8> ABS_INTERCEPT_23 =
    {40.0F / 85, 36.0F / 85, 28.0F / 85, 16.0F / 85, 16.0F / 85, 36.0F / 85, 60.0F / 85, 88.0F / 85};
static constexpr std::array<float, 8> ABS_SLOPE_45 = {8 * M_SQRT1_170,
                                                      4 * M_SQRT1_170,
                                                      4 * M_SQRT1_170,
                                                      8 * M_SQRT1_170,
                                                      -8 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -8 * M_SQRT1_170};
static constexpr std::array<float, 8> ABS_INTERCEPT_45 =
    {-12.0F / 85, -8.0F / 85, -8.0F / 85, -20.0F / 85, 44.0F / 85, 24.0F / 85, 24.0F / 85, 52.0F / 85};
// Bits 6 and 7 have intervals of width 4/sqrt(170), each entry is repeated twice.
static constexpr std::array<float, 8> ABS_SLOPE_67 = {4 * M_SQRT1_170,
                                                      4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      4 * M_SQRT1_170,
                                                      4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170,
                                                      -4 * M_SQRT1_170};
static constexpr std::array<float, 8> ABS_INTERCEPT_67 =
    {-4.0F / 85, -4.0F / 85, 12.0F / 85, 12.0F / 85, -20.0F / 85, -20.0F / 85, 28.0F / 85, 28.0F / 85};

// Scaling of the log-likelihood ratios prior to quantization.
static constexpr float LLR_SCALE = log_likelihood_ratio::max().to_int() / RANGE_LIMIT_FLOAT;
#endif // defined(HAVE_AVX512) || defined(__AVX2__)

#ifdef HAVE_AVX512
/// \brief Demodulates eight 256-QAM symbols.
/// \param[in] symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in] rcp_noise Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \return The 64 quantized log-likelihood ratios.
OCUDU_FORCE_INLINE static __m512i demod_QAM256_avx512(__m512 symbols, __m512 rcp_noise)
{
  __m512    abs_symbols = mm512::abs_ps(symbols);
  __mmask16 valid       = mm512::valid_mask(abs_symbols, rcp_noise);
  __m512i   index       = mm512::abs_interval_index(abs_symbols, 1.0F / INTERVAL_WIDTH_01, 7);

  __m512 l_value_01 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_01), mm512::load_table(ABS_INTERCEPT_01));
  l_value_01        = mm512::apply_sign_ps(l_value_01, symbols);
  __m512 l_value_23 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_23), mm512::load_table(ABS_INTERCEPT_23));
  __m512 l_value_45 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_45), mm512::load_table(ABS_INTERCEPT_45));
  __m512 l_value_67 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_67), mm512::load_table(ABS_INTERCEPT_67));

  // Scale by the noise variance reciprocal, force zero if the input is near zero, and quantize.
  __m512i llr_01 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_01, rcp_noise));
  __m512i llr_23 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_23, rcp_noise));
  __m512i llr_45 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_45, rcp_noise));
  __m512i llr_67 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_67, rcp_noise));

#ifdef __AVX512VBMI__
  // The output byte i_byte corresponds to symbol i_byte / 8, bit pair (i_byte / 2) % 4 and real or imaginary part
  // i_byte % 2. The first gather selects bits 0 to 3 and the second gather selects bits 4 to 7.
  static constexpr std::array<uint8_t, 64> gather_index = mm512::make_gather_index<64>(
      [](unsigned i_byte) { return std::make_pair((i_byte / 2) % 2, 2 * (i_byte / 8) + i_byte % 2); });
  return _mm512_mask_blend_epi8(_cvtu64_mask64(0xf0f0f0f0f0f0f0f0),
                                mm512::gather_llr(llr_01, llr_23, gather_index),
                                mm512::gather_llr(llr_45, llr_67, gather_index));
#else  // __AVX512VBMI__
  // Each 128-bit lane contains four LLRs (two symbols) per bit pair. Group them by symbol.
  __m512i llr     = mm512::pack_llr(llr_01, llr_23, llr_45, llr_67);
  __m512i shuffle = _mm512_broadcast_i32x4(_mm_setr_epi8(0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15));
  return _mm512_shuffle_epi8(llr, shuffle);
#endif // __AVX512VBMI__
}

/// \brief Demodulates a batch of up to 16 256-QAM symbols.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbol      Input constellation symbols.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal of each symbol.
/// \param[in]  nof_symbols Number of symbols.
OCUDU_FORCE_INLINE static void
demod_QAM256_batch_avx512(log_likelihood_ratio* llr, const cf_t* symbol, __m512 rcp_noise, unsigned nof_symbols)
{
  unsigned nof_symbols_0 = std::min(nof_symbols, 8U);
  mm512::store_llr(llr,
                   demod_QAM256_avx512(mm512::load_symbols(symbol, nof_symbols_0), mm512::repeat_lo(rcp_noise)),
                   8 * nof_symbols_0);
  if (nof_symbols > 8) {
    mm512::store_llr(llr + 64,
                     demod_QAM256_avx512(mm512::load_symbols(symbol + 8, nof_symbols - 8), mm512::repeat_hi(rcp_noise)),
                     8 * (nof_symbols - 8));
  }
}
#endif // HAVE_AVX512

#ifdef __AVX2__
/// \brief Demodulates four 256-QAM symbols.
/// \param[in] symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in] rcp_noise Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \return The 32 quantized log-likelihood ratios.
OCUDU_FORCE_INLINE static __m256i demod_QAM256_avx2(__m256 symbols, __m256 rcp_noise)
{
  __m256  abs_symbols = mm256::abs_ps(symbols);
  __m256  valid       = mm256::valid_mask(abs_symbols, rcp_noise);
  __m256i index       = mm256::abs_interval_index(abs_symbols, 1.0F / INTERVAL_WIDTH_01, 7);

  __m256 l_value_01 = mm256::interval_function(
      abs_symbols, index, mm256::load_table(ABS_SLOPE_01), mm256::load_table(ABS_INTERCEPT_01));
  l_value_01        = mm256::apply_sign_ps(l_value_01, symbols);
  __m256 l_value_23 = mm256::interval_function(
      abs_symbols, index, mm256::load_table(ABS_SLOPE_23), mm256::load_table(ABS_INTERCEPT_23));
  __m256 l_value_45 = mm256::interval_function(
      abs_symbols, index, mm256::load_table(ABS_SLOPE_45), mm256::load_table(ABS_INTERCEPT_45));
  __m256 l_value_67 = mm256::interval_function(
      abs_symbols, index, mm256::load_table(ABS_SLOPE_67), mm256::load_table(ABS_INTERCEPT_67));

  // Scale by the noise variance reciprocal, force zero if the input is near zero, and quantize.
  __m256i llr = mm256::pack_llr(mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_01, rcp_noise))),
                                mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_23, rcp_noise))),
                                mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_45, rcp_noise))),
                                mm256::quantize_ps(_mm256_and_ps(valid, _mm256_mul_ps(l_value_67, rcp_noise))));

  // Each 128-bit lane contains four LLRs (two symbols) per bit pair. Group them by symbol.
  return _mm256_shuffle_epi8(
      llr,
      _mm256_setr_epi8(
          0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15, 0, 1, 4, 5, 8, 9, 12, 13, 2, 3, 6, 7, 10, 11, 14, 15));
}

/// \brief Demodulates a batch of eight 256-QAM symbols.
/// \param[out] llr       Resultant log-likelihood ratios.
/// \param[in]  symbol    Input constellation symbols.
/// \param[in]  noise_var Noise variance of each symbol.
OCUDU_FORCE_INLINE static void
demod_QAM256_batch_avx2(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  __m256 rcp_noise = mm256::rcp_noise(_mm256_loadu_ps(noise_var), LLR_SCALE);
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr),
                      demod_QAM256_avx2(mm256::load_symbols(symbol), mm256::repeat_lo(rcp_noise)));
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr + 32),
                      demod_QAM256_avx2(mm256::load_symbols(symbol + 4), mm256::repeat_hi(rcp_noise)));
}
#endif // __AVX2__

#ifdef __ARM_NEON
static void demod_QAM256_neon(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  // Load symbols.
  float32x4_t symbols_0 = vld1q_f32(reinterpret_cast<const float*>(symbol + 0));
  float32x4_t symbols_1 = vld1q_f32(reinterpret_cast<const float*>(symbol + 2));

  // Load noise.
  float32x4_t noise_0 = vld1q_f32(noise_var);

  // Take the reciprocal of the noise variance.
  float32x4_t rcp_noise_0 = neon::safe_div(vdupq_n_f32(1.0f), noise_0);

  // Repeat noise values for real and imaginary parts.
  float32x4x2_t noise_rep_0  = vzipq_f32(rcp_noise_0, rcp_noise_0);
  float32x4_t   rcp_noise_0_ = noise_rep_0.val[0];
  float32x4_t   rcp_noise_1_ = noise_rep_0.val[1];

  // Calculate l_value for bits 0 and 1.
  float32x4_t l_value_01_0 =
      neon::interval_function(symbols_0, rcp_noise_0_, INTERVAL_WIDTH_01, NOF_INTERVALS_01, SLOPE_01, INTERCEPT_01);
  float32x4_t l_value_01_1 =
      neon::interval_function(symbols_1, rcp_noise_1_, INTERVAL_WIDTH_01, NOF_INTERVALS_01, SLOPE_01, INTERCEPT_01);

  // Calculate l_value for bits 2 and 3.
  float32x4_t l_value_23_0 =
      neon::interval_function(symbols_0, rcp_noise_0_, INTERVAL_WIDTH_23, NOF_INTERVALS_23, SLOPE_23, INTERCEPT_23);
  float32x4_t l_value_23_1 =
      neon::interval_function(symbols_1, rcp_noise_1_, INTERVAL_WIDTH_23, NOF_INTERVALS_23, SLOPE_23, INTERCEPT_23);

  // Calculate l_value for bits 4 and 5.
  float32x4_t l_value_45_0 =
      neon::interval_function(symbols_0, rcp_noise_0_, INTERVAL_WIDTH_45, NOF_INTERVALS_45, SLOPE_45, INTERCEPT_45);
  float32x4_t l_value_45_1 =
      neon::interval_function(symbols_1, rcp_noise_1_, INTERVAL_WIDTH_45, NOF_INTERVALS_45, SLOPE_45, INTERCEPT_45);

  // Calculate l_value for bits 6 and 7.
  float32x4_t l_value_67_0 =
      neon::interval_function(symbols_0, rcp_noise_0_, INTERVAL_WIDTH_67, NOF_INTERVALS_67, SLOPE_67, INTERCEPT_67);
  float32x4_t l_value_67_1 =
      neon::interval_function(symbols_1, rcp_noise_1_, INTERVAL_WIDTH_67, NOF_INTERVALS_67, SLOPE_67, INTERCEPT_67);

  // Re-collocate values.
  float32x4_t l_value_0 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_01_0), vreinterpretq_u64_f32(l_value_23_0)));
  float32x4_t l_value_1 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_45_0), vreinterpretq_u64_f32(l_value_67_0)));
  float32x4_t l_value_2 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_01_0), vreinterpretq_u64_f32(l_value_23_0)));
  float32x4_t l_value_3 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_45_0), vreinterpretq_u64_f32(l_value_67_0)));
  //
  float32x4_t l_value_4 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_01_1), vreinterpretq_u64_f32(l_value_23_1)));
  float32x4_t l_value_5 =
      vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_45_1), vreinterpretq_u64_f32(l_value_67_1)));
  float32x4_t l_value_6 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_01_1), vreinterpretq_u64_f32(l_value_23_1)));
  float32x4_t l_value_7 =
      vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_45_1), vreinterpretq_u64_f32(l_value_67_1)));

  // Store result.
  vst1q_s8(reinterpret_cast<int8_t*>(llr),
           neon::quantize_f32(l_value_0, l_value_1, l_value_2, l_value_3, RANGE_LIMIT_FLOAT));
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 16),
           neon::quantize_f32(l_value_4, l_value_5, l_value_6, l_value_7, RANGE_LIMIT_FLOAT));
}
#endif // __ARM_NEON

static log_likelihood_ratio demod_256QAM_symbol_01(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_01, NOF_INTERVALS_01, SLOPE_01, INTERCEPT_01);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_256QAM_symbol_23(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_23, NOF_INTERVALS_23, SLOPE_23, INTERCEPT_23);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_256QAM_symbol_45(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_45, NOF_INTERVALS_45, SLOPE_45, INTERCEPT_45);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_256QAM_symbol_67(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_67, NOF_INTERVALS_67, SLOPE_67, INTERCEPT_67);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

void ocudu::demodulate_soft_QAM256(span<log_likelihood_ratio> llrs,
                                   span<const cf_t>           symbols,
                                   span<const float>          noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), LLR_SCALE, 8, demod_QAM256_batch_avx512);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 8 symbols, including the remainder.
  mm256::demodulate<8, 8>(llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_QAM256_batch_avx2);
  return;
#endif // __AVX2__

  const cf_t*           symbols_it   = symbols.begin();
  const float*          noise_it     = noise_vars.begin();
  log_likelihood_ratio* llr_it       = llrs.begin();
  std::size_t           symbol_index = 0;

#ifdef __ARM_NEON
  // For NEON, it generates 32 LLRs simultaneously. The input is read in batches of 4 symbols.
  for (std::size_t symbol_index_end = (symbols.size() / 4) * 4; symbol_index != symbol_index_end; symbol_index += 4) {
    demod_QAM256_neon(llr_it, symbols_it, noise_it);

    llr_it += 32;
    symbols_it += 4;
    noise_it += 4;
  }
#endif // __ARM_NEON

  for (std::size_t symbol_index_end = symbols.size(); symbol_index != symbol_index_end; ++symbol_index) {
    //  Set all LLR to zero if the symbol is near zero.
    if (is_near_zero(*symbols_it)) {
      for (unsigned i_bit = 0; i_bit != 8; ++i_bit) {
        *llr_it++ = 0;
      }
      ++symbols_it;
      ++noise_it;
      continue;
    }

    float rcp_noise = 0;
    // Note: "noise_var > 0" is false also when "noise_var" is NaN.
    if (*noise_it > 0) {
      rcp_noise = 1 / (*noise_it);
    }
    *llr_it++ = demod_256QAM_symbol_01(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_01(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_23(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_23(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_45(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_45(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_67(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_256QAM_symbol_67(std::imag(*symbols_it), rcp_noise);
    ++symbols_it;
    ++noise_it;
  }
}
