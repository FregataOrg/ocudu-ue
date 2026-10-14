// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "demodulation_mapper_impl.h"
#include "demodulation_mapper_qam1024.h"
#include "demodulation_mapper_qam16.h"
#include "demodulation_mapper_qam256.h"
#include "demodulation_mapper_qam64.h"
#include "demodulation_mapper_qpsk.h"
#include "ocudu/support/ocudu_assert.h"

#if defined(__AVX512F__) && defined(__AVX512BW__) && defined(__AVX512DQ__) &&                                          \
    ((defined(__clang__) && (__clang_major__ > 4)) || (defined(__GNUC__) && (__GNUC__ > 9)))
#define HAVE_AVX512
#include "avx512_helpers.h"
#endif

#ifdef __AVX2__
#include "avx2_helpers.h"
#endif // __AVX2__

using namespace ocudu;

// Maximum (absolute) value considered for quantization. Larger values will be clipped.
static constexpr float BPSK_RANGE_LIMIT_FLOAT = 24;

#if defined(HAVE_AVX512) || defined(__AVX2__)
// Gain of the BPSK log-likelihood ratios, including the scaling prior to quantization.
static constexpr float BPSK_LLR_GAIN =
    2.0F * M_SQRT2f32 * log_likelihood_ratio::max().to_int() / BPSK_RANGE_LIMIT_FLOAT;
#endif // defined(HAVE_AVX512) || defined(__AVX2__)

#ifdef HAVE_AVX512
/// \brief Demodulates a batch of up to 16 BPSK or \f$\pi/2\f$-BPSK symbols with AVX512 instructions.
/// \tparam IsPi2 Set to true for \f$\pi/2\f$-BPSK, false for BPSK.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbol      Input constellation symbols. The first symbol must have an even index.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal of each symbol.
/// \param[in]  nof_symbols Number of symbols.
template <bool IsPi2>
OCUDU_FORCE_INLINE static void
demod_BPSK_batch_avx512(log_likelihood_ratio* llr, const cf_t* symbol, __m512 rcp_noise, unsigned nof_symbols)
{
  __m512 symbols_0 = mm512::load_symbols(symbol, std::min(nof_symbols, 8U));
  __m512 symbols_1 = mm512::load_symbols(symbol + 8, std::max(nof_symbols, 8U) - 8);

  // Separate the real and imaginary parts of the sixteen symbols.
  __m512 real = _mm512_permutex2var_ps(
      symbols_0, _mm512_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30), symbols_1);
  __m512 imag = _mm512_permutex2var_ps(
      symbols_0, _mm512_setr_epi32(1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 25, 27, 29, 31), symbols_1);
  if (IsPi2) {
    // Odd-indexed symbols are rotated by -pi/2, which is equivalent to negating their real part.
    real = _mm512_castsi512_ps(_mm512_xor_si512(_mm512_castps_si512(real),
                                                _mm512_setr_epi32(0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN,
                                                                  0,
                                                                  INT32_MIN)));
  }
  __m512 sum = _mm512_add_ps(real, imag);

  // NaN symbols and infinite symbols with invalid noise variance result in NaN, which is quantized to zero.
  __m512i llr_i32 = mm512::quantize_nan_ps(_mm512_mul_ps(sum, rcp_noise));

#ifdef __AVX512VBMI__
  // Gather the least significant byte of each 32-bit LLR.
  static constexpr std::array<uint8_t, 64> gather_index =
      mm512::make_gather_index<16>([](unsigned i_byte) { return std::make_pair(0U, i_byte); });
  __m512i packed = _mm512_permutexvar_epi8(_mm512_loadu_si512(gather_index.data()), llr_i32);
#else  // __AVX512VBMI__
  // Each 128-bit lane contains four LLRs, gather them in the first lane.
  __m512i packed = mm512::pack_llr(llr_i32, llr_i32, llr_i32, llr_i32);
  packed         = _mm512_permutexvar_epi32(_mm512_setr_epi32(0, 4, 8, 12, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0), packed);
#endif // __AVX512VBMI__

  mm512::store_llr(llr, packed, nof_symbols);
}
#endif // HAVE_AVX512

#ifdef __AVX2__
/// \brief Demodulates eight BPSK or \f$\pi/2\f$-BPSK symbols with AVX2 instructions.
/// \tparam IsPi2 Set to true for \f$\pi/2\f$-BPSK, false for BPSK.
/// \param[in] symbol    Input constellation symbols. The first symbol must have an even index.
/// \param[in] noise_var Noise variance of each symbol.
/// \return The eight quantized log-likelihood ratios as 32-bit integers.
template <bool IsPi2>
OCUDU_FORCE_INLINE static __m256i demod_BPSK_avx2(const cf_t* symbol, const float* noise_var)
{
  __m256 symbols_0 = mm256::load_symbols(symbol);
  __m256 symbols_1 = mm256::load_symbols(symbol + 4);

  // Real and imaginary parts of the symbols in the order 0, 1, 4, 5, 2, 3, 6 and 7.
  __m256 real = _mm256_shuffle_ps(symbols_0, symbols_1, _MM_SHUFFLE(2, 0, 2, 0));
  __m256 imag = _mm256_shuffle_ps(symbols_0, symbols_1, _MM_SHUFFLE(3, 1, 3, 1));
  if (IsPi2) {
    // Odd-indexed symbols are rotated by -pi/2, which is equivalent to negating their real part.
    real = _mm256_xor_ps(real, _mm256_setr_ps(0.0F, -0.0F, 0.0F, -0.0F, 0.0F, -0.0F, 0.0F, -0.0F));
  }
  __m256 sum = _mm256_add_ps(real, imag);

  // Sort the symbols.
  sum = _mm256_castpd_ps(_mm256_permute4x64_pd(_mm256_castps_pd(sum), _MM_SHUFFLE(3, 1, 2, 0)));

  // NaN symbols and infinite symbols with invalid noise variance result in NaN, which is quantized to zero.
  __m256 rcp_noise = mm256::rcp_noise(_mm256_loadu_ps(noise_var), BPSK_LLR_GAIN);
  return mm256::quantize_nan_ps(_mm256_mul_ps(sum, rcp_noise));
}

/// \brief Demodulates a batch of 32 BPSK or \f$\pi/2\f$-BPSK symbols with AVX2 instructions.
/// \tparam IsPi2 Set to true for \f$\pi/2\f$-BPSK, false for BPSK.
/// \param[out] llr       Resultant log-likelihood ratios.
/// \param[in]  symbol    Input constellation symbols. The first symbol must have an even index.
/// \param[in]  noise_var Noise variance of each symbol.
template <bool IsPi2>
OCUDU_FORCE_INLINE static void
demod_BPSK_batch_avx2(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  __m256i llr_i8 = mm256::pack_llr(demod_BPSK_avx2<IsPi2>(symbol, noise_var),
                                   demod_BPSK_avx2<IsPi2>(symbol + 8, noise_var + 8),
                                   demod_BPSK_avx2<IsPi2>(symbol + 16, noise_var + 16),
                                   demod_BPSK_avx2<IsPi2>(symbol + 24, noise_var + 24));

  // Each 128-bit lane contains four LLRs of each group of eight symbols, sort them.
  llr_i8 = _mm256_permutevar8x32_epi32(llr_i8, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
  _mm256_storeu_si256(reinterpret_cast<__m256i*>(llr), llr_i8);
}
#endif // __AVX2__

static log_likelihood_ratio demod_BPSK_symbol(cf_t z, float noise_var, float range_limit)
{
  // Note: "noise_var > 0" is false also when "noise_var" is NaN.
  if (!(noise_var > 0)) {
    return 0;
  }
  float l_value = 2.0F * M_SQRT2f32 * (std::real(z) + std::imag(z)) / noise_var;
  return log_likelihood_ratio::quantize(l_value, range_limit);
}

static void
demodulate_soft_BPSK(span<log_likelihood_ratio> llrs, span<const cf_t> symbols, span<const float> noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), BPSK_LLR_GAIN, 1, demod_BPSK_batch_avx512<false>);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 32 symbols, including the remainder.
  mm256::demodulate<32, 1>(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_BPSK_batch_avx2<false>);
  return;
#endif // __AVX2__

  std::transform(symbols.begin(), symbols.end(), noise_vars.begin(), llrs.begin(), [](cf_t z, float n) {
    return demod_BPSK_symbol(z, n, BPSK_RANGE_LIMIT_FLOAT);
  });
}

static void
demodulate_soft_PI_2_BPSK(span<log_likelihood_ratio> llrs, span<const cf_t> symbols, span<const float> noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), BPSK_LLR_GAIN, 1, demod_BPSK_batch_avx512<true>);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 32 symbols, including the remainder.
  mm256::demodulate<32, 1>(llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_BPSK_batch_avx2<true>);
  return;
#endif // __AVX2__

  // Even-indexed symbols.
  auto*       out = llrs.begin();
  const auto* in  = symbols.begin();
  const auto* n   = noise_vars.begin();
  for (; out < llrs.end(); out += 2, in += 2, n += 2) {
    *out = demod_BPSK_symbol(*in, *n, BPSK_RANGE_LIMIT_FLOAT);
  }

  // Odd-indexed symbols.
  out = llrs.begin() + 1;
  in  = symbols.begin() + 1;
  n   = noise_vars.begin() + 1;
  for (; out < llrs.end(); out += 2, in += 2, n += 2) {
    *out = demod_BPSK_symbol(cf_t(std::imag(*in), -std::real(*in)), *n, BPSK_RANGE_LIMIT_FLOAT);
  }
}

void demodulation_mapper_impl::demodulate_soft(span<log_likelihood_ratio> llrs,
                                               span<const cf_t>           symbols,
                                               span<const float>          noise_vars,
                                               modulation_scheme          mod)
{
  ocudu_assert(symbols.size() == noise_vars.size(), "Inputs symbols and noise_vars must have the same length.");
  ocudu_assert(symbols.size() * get_bits_per_symbol(mod) == llrs.size(), "Input and output lengths are incompatible.");

  switch (mod) {
    case modulation_scheme::BPSK:
      demodulate_soft_BPSK(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::PI_2_BPSK:
      demodulate_soft_PI_2_BPSK(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::QPSK:
      demodulate_soft_QPSK(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::QAM16:
      demodulate_soft_QAM16(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::QAM64:
      demodulate_soft_QAM64(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::QAM256:
      demodulate_soft_QAM256(llrs, symbols, noise_vars);
      break;
    case modulation_scheme::QAM1024:
      demodulate_soft_QAM1024(llrs, symbols, noise_vars);
      break;
    default:
      ocudu_assertion_failure("Invalid modulation scheme.");
  }
}
