// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "demodulation_mapper_qam1024.h"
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

// Square root of 1/682.
static constexpr float M_SQRT1_682 = 0x1.39b01ap-5F;

// Maximum (absolute) value considered for quantization. Larger values will be clipped.
static constexpr float                               RANGE_LIMIT_FLOAT = 20;
static constexpr float                               INTERVAL_WIDTH_01 = 2.0F * M_SQRT1_682;
static constexpr unsigned                            NOF_INTERVALS_01  = 32;
static constexpr std::array<float, NOF_INTERVALS_01> SLOPE_01          = {
    64.0F * M_SQRT1_682, 60.0F * M_SQRT1_682, 56.0F * M_SQRT1_682, 52.0F * M_SQRT1_682, 48.0F * M_SQRT1_682,
    44.0F * M_SQRT1_682, 40.0F * M_SQRT1_682, 36.0F * M_SQRT1_682, 32.0F * M_SQRT1_682, 28.0F * M_SQRT1_682,
    24.0F * M_SQRT1_682, 20.0F * M_SQRT1_682, 16.0F * M_SQRT1_682, 12.0F * M_SQRT1_682, 8.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,  12.0F * M_SQRT1_682, 16.0F * M_SQRT1_682,
    20.0F * M_SQRT1_682, 24.0F * M_SQRT1_682, 28.0F * M_SQRT1_682, 32.0F * M_SQRT1_682, 36.0F * M_SQRT1_682,
    40.0F * M_SQRT1_682, 44.0F * M_SQRT1_682, 48.0F * M_SQRT1_682, 52.0F * M_SQRT1_682, 56.0F * M_SQRT1_682,
    60.0F * M_SQRT1_682, 64.0F * M_SQRT1_682,
};
static constexpr std::array<float, NOF_INTERVALS_01> INTERCEPT_01 = {
    480.0F / 341.0F,
    420.0F / 341.0F,
    364.0F / 341.0F,
    312.0F / 341.0F,
    24.0F / 31.0F,
    20.0F / 31.0F,
    180.0F / 341.0F,
    144.0F / 341.0F,
    112.0F / 341.0F,
    84.0F / 341.0F,
    60.0F / 341.0F,
    40.0F / 341.0F,
    24.0F / 341.0F,
    12.0F / 341.0F,
    4.0F / 341.0F,
    0.0F,
    0.0F,
    -4.0F / 341.0F,
    -12.0F / 341.0F,
    -24.0F / 341.0F,
    -40.0F / 341.0F,
    -60.0F / 341.0F,
    -84.0F / 341.0F,
    -112.0F / 341.0F,
    -144.0F / 341.0F,
    -180.0F / 341.0F,
    -20.0F / 31.0F,
    -24.0F / 31.0F,
    -312.0F / 341.0F,
    -364.0F / 341.0F,
    -420.0F / 341.0F,
    -480.0F / 341.0F,
};

static constexpr float                               INTERVAL_WIDTH_23 = 2.0F * M_SQRT1_682;
static constexpr unsigned                            NOF_INTERVALS_23  = 32;
static constexpr std::array<float, NOF_INTERVALS_23> SLOPE_23          = {
    32.0F * M_SQRT1_682,  28.0F * M_SQRT1_682,  24.0F * M_SQRT1_682,  20.0F * M_SQRT1_682,  16.0F * M_SQRT1_682,
    12.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,   4.0F * M_SQRT1_682,   4.0F * M_SQRT1_682,   8.0F * M_SQRT1_682,
    12.0F * M_SQRT1_682,  16.0F * M_SQRT1_682,  20.0F * M_SQRT1_682,  24.0F * M_SQRT1_682,  28.0F * M_SQRT1_682,
    32.0F * M_SQRT1_682,  -32.0F * M_SQRT1_682, -28.0F * M_SQRT1_682, -24.0F * M_SQRT1_682, -20.0F * M_SQRT1_682,
    -16.0F * M_SQRT1_682, -12.0F * M_SQRT1_682, -8.0F * M_SQRT1_682,  -4.0F * M_SQRT1_682,  -4.0F * M_SQRT1_682,
    -8.0F * M_SQRT1_682,  -12.0F * M_SQRT1_682, -16.0F * M_SQRT1_682, -20.0F * M_SQRT1_682, -24.0F * M_SQRT1_682,
    -28.0F * M_SQRT1_682, -32.0F * M_SQRT1_682,
};
static constexpr std::array<float, NOF_INTERVALS_23> INTERCEPT_23 = {
    368.0F / 341.0F, 28.0F / 31.0F,   252.0F / 341.0F, 200.0F / 341.0F, 152.0F / 341.0F, 108.0F / 341.0F,
    68.0F / 341.0F,  32.0F / 341.0F,  32.0F / 341.0F,  60.0F / 341.0F,  84.0F / 341.0F,  104.0F / 341.0F,
    120.0F / 341.0F, 12.0F / 31.0F,   140.0F / 341.0F, 144.0F / 341.0F, 144.0F / 341.0F, 140.0F / 341.0F,
    12.0F / 31.0F,   120.0F / 341.0F, 104.0F / 341.0F, 84.0F / 341.0F,  60.0F / 341.0F,  32.0F / 341.0F,
    32.0F / 341.0F,  68.0F / 341.0F,  108.0F / 341.0F, 152.0F / 341.0F, 200.0F / 341.0F, 252.0F / 341.0F,
    28.0F / 31.0F,   368.0F / 341.0F,
};

static constexpr float                               INTERVAL_WIDTH_45 = 2.0F * M_SQRT1_682;
static constexpr unsigned                            NOF_INTERVALS_45  = 32;
static constexpr std::array<float, NOF_INTERVALS_45> SLOPE_45          = {
    16.0F * M_SQRT1_682,  12.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,   4.0F * M_SQRT1_682,
    8.0F * M_SQRT1_682,   12.0F * M_SQRT1_682,  16.0F * M_SQRT1_682, -16.0F * M_SQRT1_682, -12.0F * M_SQRT1_682,
    -8.0F * M_SQRT1_682,  -4.0F * M_SQRT1_682,  -4.0F * M_SQRT1_682, -8.0F * M_SQRT1_682,  -12.0F * M_SQRT1_682,
    -16.0F * M_SQRT1_682, 16.0F * M_SQRT1_682,  12.0F * M_SQRT1_682, 8.0F * M_SQRT1_682,   4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,   8.0F * M_SQRT1_682,   12.0F * M_SQRT1_682, 16.0F * M_SQRT1_682,  -16.0F * M_SQRT1_682,
    -12.0F * M_SQRT1_682, -8.0F * M_SQRT1_682,  -4.0F * M_SQRT1_682, -4.0F * M_SQRT1_682,  -8.0F * M_SQRT1_682,
    -12.0F * M_SQRT1_682, -16.0F * M_SQRT1_682,
};
static constexpr std::array<float, NOF_INTERVALS_45> INTERCEPT_45 = {
    216.0F / 341.0F, 156.0F / 341.0F, 100.0F / 341.0F, 48.0F / 341.0F,  48.0F / 341.0F,  92.0F / 341.0F,
    12.0F / 31.0F,   168.0F / 341.0F, -8.0F / 31.0F,   -60.0F / 341.0F, -36.0F / 341.0F, -16.0F / 341.0F,
    -16.0F / 341.0F, -28.0F / 341.0F, -36.0F / 341.0F, -40.0F / 341.0F, -40.0F / 341.0F, -36.0F / 341.0F,
    -28.0F / 341.0F, -16.0F / 341.0F, -16.0F / 341.0F, -36.0F / 341.0F, -60.0F / 341.0F, -8.0F / 31.0F,
    168.0F / 341.0F, 12.0F / 31.0F,   92.0F / 341.0F,  48.0F / 341.0F,  48.0F / 341.0F,  100.0F / 341.0F,
    156.0F / 341.0F, 216.0F / 341.0F,
};

static constexpr float                               INTERVAL_WIDTH_67 = 2.0F * M_SQRT1_682;
static constexpr unsigned                            NOF_INTERVALS_67  = 32;
static constexpr std::array<float, NOF_INTERVALS_67> SLOPE_67          = {
    8.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,  -8.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682, -4.0F * M_SQRT1_682, -8.0F * M_SQRT1_682, 8.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,  -8.0F * M_SQRT1_682, -4.0F * M_SQRT1_682, -4.0F * M_SQRT1_682,
    -8.0F * M_SQRT1_682, 8.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,
    -8.0F * M_SQRT1_682, -4.0F * M_SQRT1_682, -4.0F * M_SQRT1_682, -8.0F * M_SQRT1_682, 8.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,  4.0F * M_SQRT1_682,  8.0F * M_SQRT1_682,  -8.0F * M_SQRT1_682, -4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682, -8.0F * M_SQRT1_682,
};

static constexpr std::array<float, NOF_INTERVALS_67> INTERCEPT_67 = {
    116.0F / 341.0F, 56.0F / 341.0F,  56.0F / 341.0F,  108.0F / 341.0F, -84.0F / 341.0F, -40.0F / 341.0F,
    -40.0F / 341.0F, -76.0F / 341.0F, 52.0F / 341.0F,  24.0F / 341.0F,  24.0F / 341.0F,  4.0F / 31.0F,
    -20.0F / 341.0F, -8.0F / 341.0F,  -8.0F / 341.0F,  -12.0F / 341.0F, -12.0F / 341.0F, -8.0F / 341.0F,
    -8.0F / 341.0F,  -20.0F / 341.0F, 4.0F / 31.0F,    24.0F / 341.0F,  24.0F / 341.0F,  52.0F / 341.0F,
    -76.0F / 341.0F, -40.0F / 341.0F, -40.0F / 341.0F, -84.0F / 341.0F, 108.0F / 341.0F, 56.0F / 341.0F,
    56.0F / 341.0F,  116.0F / 341.0F,
};

static constexpr float                               INTERVAL_WIDTH_89 = 4.0F * M_SQRT1_682;
static constexpr unsigned                            NOF_INTERVALS_89  = 16;
static constexpr std::array<float, NOF_INTERVALS_89> SLOPE_89          = {
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
    4.0F * M_SQRT1_682,
    -4.0F * M_SQRT1_682,
};
static constexpr std::array<float, NOF_INTERVALS_89> INTERCEPT_89 = {
    60.0F / 341.0F,
    -52.0F / 341.0F,
    4.0F / 31.0F,
    -36.0F / 341.0F,
    28.0F / 341.0F,
    -20.0F / 341.0F,
    12.0F / 341.0F,
    -4.0F / 341.0F,
    -4.0F / 341.0F,
    12.0F / 341.0F,
    -20.0F / 341.0F,
    28.0F / 341.0F,
    -36.0F / 341.0F,
    4.0F / 31.0F,
    -52.0F / 341.0F,
    60.0F / 341.0F,
};

#if defined(HAVE_AVX512) || defined(__AVX2__)
/// \brief Creates a sixteen-entry look-up table for evaluating a function on the magnitude of its input.
///
/// The functions above are odd (bits 0 and 1) or even (the other bits). The AVX512 and AVX2 implementations evaluate
/// them on the magnitude of the real and imaginary parts, using the positive half of the tables with a common interval
/// width of 2/sqrt(682). The tables with sixteen intervals of width 4/sqrt(682) repeat each entry twice.
template <std::size_t N>
static constexpr std::array<float, 16> make_abs_table(const std::array<float, N>& table)
{
  std::array<float, 16> abs_table = {};
  for (unsigned i_entry = 0; i_entry != 16; ++i_entry) {
    abs_table[i_entry] = table[N / 2 + (i_entry * N) / 32];
  }
  return abs_table;
}

static constexpr std::array<float, 16> ABS_SLOPE_01     = make_abs_table(SLOPE_01);
static constexpr std::array<float, 16> ABS_INTERCEPT_01 = make_abs_table(INTERCEPT_01);
static constexpr std::array<float, 16> ABS_SLOPE_23     = make_abs_table(SLOPE_23);
static constexpr std::array<float, 16> ABS_INTERCEPT_23 = make_abs_table(INTERCEPT_23);
static constexpr std::array<float, 16> ABS_SLOPE_45     = make_abs_table(SLOPE_45);
static constexpr std::array<float, 16> ABS_INTERCEPT_45 = make_abs_table(INTERCEPT_45);
static constexpr std::array<float, 16> ABS_SLOPE_67     = make_abs_table(SLOPE_67);
static constexpr std::array<float, 16> ABS_INTERCEPT_67 = make_abs_table(INTERCEPT_67);
static constexpr std::array<float, 16> ABS_SLOPE_89     = make_abs_table(SLOPE_89);
static constexpr std::array<float, 16> ABS_INTERCEPT_89 = make_abs_table(INTERCEPT_89);

// Scaling of the log-likelihood ratios prior to quantization.
static constexpr float LLR_SCALE = log_likelihood_ratio::max().to_int() / RANGE_LIMIT_FLOAT;
#endif // defined(HAVE_AVX512) || defined(__AVX2__)

#ifdef HAVE_AVX512
#ifdef __AVX512VBMI__
/// \brief Creates the byte index that places the log-likelihood ratios of eight symbols in output order.
///
/// The first source register contains the bits 0 to 7 packed by \ref mm512::pack_llr. The second source register
/// contains the bits 8 and 9 as 32-bit integers. The first 64 entries select the first output register and the
/// following 16 entries select the second one.
static constexpr std::array<uint8_t, 128> make_QAM1024_index()
{
  std::array<uint8_t, 128> index = {};
  for (unsigned i_byte = 0; i_byte != 80; ++i_byte) {
    unsigned i_symbol = i_byte / 10;
    unsigned i_pair   = (i_byte % 10) / 2;
    unsigned i_part   = i_byte % 2;
    if (i_pair < 4) {
      // Each 128-bit lane contains four LLRs (two symbols) per bit pair.
      index[i_byte] = static_cast<uint8_t>(16 * (i_symbol / 2) + 4 * i_pair + 2 * (i_symbol % 2) + i_part);
    } else {
      index[i_byte] = static_cast<uint8_t>(64 + 4 * (2 * i_symbol + i_part));
    }
  }
  return index;
}
#else  // __AVX512VBMI__
/// \brief Creates the 16-bit index that places the log-likelihood ratios of eight symbols in output order.
///
/// Each 16-bit word contains the real and imaginary parts of a bit pair. The first source register contains the bits
/// 0 to 7 packed by \ref mm512::pack_llr. The second source register contains the bits 8 and 9 in symbol order. The
/// first 32 entries select the first output register and the following 8 entries select the second one.
static constexpr std::array<uint16_t, 64> make_QAM1024_index()
{
  std::array<uint16_t, 64> index = {};
  for (unsigned i_word = 0; i_word != 40; ++i_word) {
    unsigned i_symbol = i_word / 5;
    unsigned i_pair   = i_word % 5;
    if (i_pair < 4) {
      // Each 128-bit lane contains two words (two symbols) per bit pair.
      index[i_word] = static_cast<uint16_t>(8 * (i_symbol / 2) + 2 * i_pair + i_symbol % 2);
    } else {
      index[i_word] = static_cast<uint16_t>(32 + i_symbol);
    }
  }
  return index;
}
#endif // __AVX512VBMI__

/// \brief Demodulates up to eight 1024-QAM symbols.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbols     Interleaved real and imaginary parts of the symbols.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \param[in]  nof_symbols Number of symbols.
OCUDU_FORCE_INLINE static void
demod_QAM1024_avx512(log_likelihood_ratio* llr, __m512 symbols, __m512 rcp_noise, unsigned nof_symbols)
{
  __m512    abs_symbols = mm512::abs_ps(symbols);
  __mmask16 valid       = mm512::valid_mask(abs_symbols, rcp_noise);
  __m512i   index       = mm512::abs_interval_index(abs_symbols, 1.0F / INTERVAL_WIDTH_01, 15);

  __m512 l_value_01 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_01), mm512::load_table(ABS_INTERCEPT_01));
  l_value_01        = mm512::apply_sign_ps(l_value_01, symbols);
  __m512 l_value_23 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_23), mm512::load_table(ABS_INTERCEPT_23));
  __m512 l_value_45 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_45), mm512::load_table(ABS_INTERCEPT_45));
  __m512 l_value_67 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_67), mm512::load_table(ABS_INTERCEPT_67));
  __m512 l_value_89 = mm512::interval_function(
      abs_symbols, index, mm512::load_table(ABS_SLOPE_89), mm512::load_table(ABS_INTERCEPT_89));

  // Scale by the noise variance reciprocal, force zero if the input is near zero, and quantize.
  __m512i llr_01 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_01, rcp_noise));
  __m512i llr_23 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_23, rcp_noise));
  __m512i llr_45 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_45, rcp_noise));
  __m512i llr_67 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_67, rcp_noise));
  __m512i llr_89 = mm512::quantize_ps(_mm512_maskz_mul_ps(valid, l_value_89, rcp_noise));

  // Pack the bits 0 to 7 and place all the LLRs in output order, see make_QAM1024_index.
  __m512i                     llr_07       = mm512::pack_llr(llr_01, llr_23, llr_45, llr_67);
  static constexpr std::array output_index = make_QAM1024_index();
#ifdef __AVX512VBMI__
  __m512i output_0 = _mm512_permutex2var_epi8(llr_07, _mm512_loadu_si512(output_index.data()), llr_89);
  __m512i output_1 = _mm512_permutex2var_epi8(llr_07, _mm512_loadu_si512(output_index.data() + 64), llr_89);
#else  // __AVX512VBMI__
  __m512i llr_89_i8 = _mm512_castsi128_si512(_mm512_cvtepi32_epi8(llr_89));
  __m512i output_0  = _mm512_permutex2var_epi16(llr_07, _mm512_loadu_si512(output_index.data()), llr_89_i8);
  __m512i output_1  = _mm512_permutex2var_epi16(llr_07, _mm512_loadu_si512(output_index.data() + 32), llr_89_i8);
#endif // __AVX512VBMI__

  unsigned nof_bytes = 10 * nof_symbols;
  mm512::store_llr(llr, output_0, std::min(nof_bytes, 64U));
  if (nof_bytes > 64) {
    mm512::store_llr(llr + 64, output_1, nof_bytes - 64);
  }
}

/// \brief Demodulates a batch of up to 16 1024-QAM symbols.
/// \param[out] llr         Resultant log-likelihood ratios.
/// \param[in]  symbol      Input constellation symbols.
/// \param[in]  rcp_noise   Scaled noise variance reciprocal of each symbol.
/// \param[in]  nof_symbols Number of symbols.
OCUDU_FORCE_INLINE static void
demod_QAM1024_batch_avx512(log_likelihood_ratio* llr, const cf_t* symbol, __m512 rcp_noise, unsigned nof_symbols)
{
  unsigned nof_symbols_0 = std::min(nof_symbols, 8U);
  demod_QAM1024_avx512(llr, mm512::load_symbols(symbol, nof_symbols_0), mm512::repeat_lo(rcp_noise), nof_symbols_0);
  if (nof_symbols > 8) {
    demod_QAM1024_avx512(
        llr + 80, mm512::load_symbols(symbol + 8, nof_symbols - 8), mm512::repeat_hi(rcp_noise), nof_symbols - 8);
  }
}
#endif // HAVE_AVX512

#ifdef __AVX2__
/// Scaled log-likelihood ratios of four 1024-QAM symbols in output order, prior to quantization.
struct qam1024_avx2_l_values {
  __m256 value[5];
};

/// \brief Computes the scaled log-likelihood ratios of four 1024-QAM symbols.
/// \param[in] symbols   Interleaved real and imaginary parts of the symbols.
/// \param[in] rcp_noise Scaled noise variance reciprocal corresponding to each value of \c symbols.
/// \return The 40 log-likelihood ratios in output order, prior to quantization.
OCUDU_FORCE_INLINE static qam1024_avx2_l_values demod_QAM1024_avx2(__m256 symbols, __m256 rcp_noise)
{
  __m256  abs_symbols = mm256::abs_ps(symbols);
  __m256  valid       = mm256::valid_mask(abs_symbols, rcp_noise);
  __m256i index       = mm256::abs_interval_index(abs_symbols, 1.0F / INTERVAL_WIDTH_01, 15);
  __m256  upper       = mm256::upper_index_mask(index);

  __m256 l_value_01 = mm256::interval_function(
      abs_symbols, index, upper, mm256::load_table(ABS_SLOPE_01), mm256::load_table(ABS_INTERCEPT_01));
  l_value_01        = mm256::apply_sign_ps(l_value_01, symbols);
  __m256 l_value_23 = mm256::interval_function(
      abs_symbols, index, upper, mm256::load_table(ABS_SLOPE_23), mm256::load_table(ABS_INTERCEPT_23));
  __m256 l_value_45 = mm256::interval_function(
      abs_symbols, index, upper, mm256::load_table(ABS_SLOPE_45), mm256::load_table(ABS_INTERCEPT_45));
  __m256 l_value_67 = mm256::interval_function(
      abs_symbols, index, upper, mm256::load_table(ABS_SLOPE_67), mm256::load_table(ABS_INTERCEPT_67));
  __m256 l_value_89 = mm256::interval_function(
      abs_symbols, index, upper, mm256::load_table(ABS_SLOPE_89), mm256::load_table(ABS_INTERCEPT_89));

  // Scale by the noise variance reciprocal and force zero if the input is near zero.
  l_value_01 = _mm256_and_ps(valid, _mm256_mul_ps(l_value_01, rcp_noise));
  l_value_23 = _mm256_and_ps(valid, _mm256_mul_ps(l_value_23, rcp_noise));
  l_value_45 = _mm256_and_ps(valid, _mm256_mul_ps(l_value_45, rcp_noise));
  l_value_67 = _mm256_and_ps(valid, _mm256_mul_ps(l_value_67, rcp_noise));
  l_value_89 = _mm256_and_ps(valid, _mm256_mul_ps(l_value_89, rcp_noise));

  // Each register contains the real and imaginary parts of a bit pair for the four symbols. Transpose the pairs so
  // that the LLRs of each symbol are contiguous.
  __m256 pairs_0 = _mm256_shuffle_ps(l_value_01, l_value_23, _MM_SHUFFLE(1, 0, 1, 0));
  __m256 pairs_1 = _mm256_shuffle_ps(l_value_45, l_value_67, _MM_SHUFFLE(1, 0, 1, 0));
  __m256 pairs_2 = _mm256_shuffle_ps(l_value_89, l_value_01, _MM_SHUFFLE(3, 2, 1, 0));
  __m256 pairs_3 = _mm256_shuffle_ps(l_value_23, l_value_45, _MM_SHUFFLE(3, 2, 3, 2));
  __m256 pairs_4 = _mm256_shuffle_ps(l_value_67, l_value_89, _MM_SHUFFLE(3, 2, 3, 2));
  return {{_mm256_permute2f128_ps(pairs_0, pairs_1, 0x20),
           _mm256_permute2f128_ps(pairs_2, pairs_3, 0x20),
           _mm256_permute2f128_ps(pairs_4, pairs_0, 0x30),
           _mm256_permute2f128_ps(pairs_1, pairs_2, 0x31),
           _mm256_permute2f128_ps(pairs_3, pairs_4, 0x31)}};
}

/// \brief Quantizes four registers of log-likelihood ratios and packs them in the order of the arguments.
OCUDU_FORCE_INLINE static __m256i quantize_QAM1024_avx2(__m256 value_0, __m256 value_1, __m256 value_2, __m256 value_3)
{
  __m256i llr = mm256::pack_llr(mm256::quantize_ps(value_0),
                                mm256::quantize_ps(value_1),
                                mm256::quantize_ps(value_2),
                                mm256::quantize_ps(value_3));

  // The packing interleaves the 128-bit lanes of the inputs.
  return _mm256_permutevar8x32_epi32(llr, _mm256_setr_epi32(0, 4, 1, 5, 2, 6, 3, 7));
}

/// \brief Demodulates a batch of eight 1024-QAM symbols.
/// \param[out] llr       Resultant log-likelihood ratios.
/// \param[in]  symbol    Input constellation symbols.
/// \param[in]  noise_var Noise variance of each symbol.
OCUDU_FORCE_INLINE static void
demod_QAM1024_batch_avx2(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  __m256                rcp_noise = mm256::rcp_noise(_mm256_loadu_ps(noise_var), LLR_SCALE);
  qam1024_avx2_l_values l_value_0 = demod_QAM1024_avx2(mm256::load_symbols(symbol), mm256::repeat_lo(rcp_noise));
  qam1024_avx2_l_values l_value_1 = demod_QAM1024_avx2(mm256::load_symbols(symbol + 4), mm256::repeat_hi(rcp_noise));

  _mm256_storeu_si256(
      reinterpret_cast<__m256i*>(llr),
      quantize_QAM1024_avx2(l_value_0.value[0], l_value_0.value[1], l_value_0.value[2], l_value_0.value[3]));
  _mm256_storeu_si256(
      reinterpret_cast<__m256i*>(llr + 32),
      quantize_QAM1024_avx2(l_value_0.value[4], l_value_1.value[0], l_value_1.value[1], l_value_1.value[2]));
  _mm_storeu_si128(reinterpret_cast<__m128i*>(llr + 64),
                   _mm256_castsi256_si128(quantize_QAM1024_avx2(
                       l_value_1.value[3], l_value_1.value[4], l_value_1.value[3], l_value_1.value[4])));
}
#endif // __AVX2__

#ifdef __ARM_NEON
// Computes the l_values of two symbols and collocates them contiguously in five NEON registers.
static void demod_QAM1024_neon_two_symbols(float32x4_t  symbols,
                                           float32x4_t  rcp_noise,
                                           float32x4_t& l_value_0,
                                           float32x4_t& l_value_1,
                                           float32x4_t& l_value_2,
                                           float32x4_t& l_value_3,
                                           float32x4_t& l_value_4)
{
  // Calculate l_value for bits 0 and 1.
  float32x4_t l_value_01 =
      neon::interval_function(symbols, rcp_noise, INTERVAL_WIDTH_01, NOF_INTERVALS_01, SLOPE_01, INTERCEPT_01);

  // Calculate l_value for bits 2 and 3.
  float32x4_t l_value_23 =
      neon::interval_function(symbols, rcp_noise, INTERVAL_WIDTH_23, NOF_INTERVALS_23, SLOPE_23, INTERCEPT_23);

  // Calculate l_value for bits 4 and 5.
  float32x4_t l_value_45 =
      neon::interval_function(symbols, rcp_noise, INTERVAL_WIDTH_45, NOF_INTERVALS_45, SLOPE_45, INTERCEPT_45);

  // Calculate l_value for bits 6 and 7.
  float32x4_t l_value_67 =
      neon::interval_function(symbols, rcp_noise, INTERVAL_WIDTH_67, NOF_INTERVALS_67, SLOPE_67, INTERCEPT_67);

  // Calculate l_value for bits 8 and 9.
  float32x4_t l_value_89 =
      neon::interval_function(symbols, rcp_noise, INTERVAL_WIDTH_89, NOF_INTERVALS_89, SLOPE_89, INTERCEPT_89);

  // Re-collocate values.
  l_value_0 = vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_01), vreinterpretq_u64_f32(l_value_23)));
  l_value_1 = vreinterpretq_f32_u64(vtrn1q_u64(vreinterpretq_u64_f32(l_value_45), vreinterpretq_u64_f32(l_value_67)));
  l_value_2 = vreinterpretq_f32_u64(
      vtrn1q_u64(vreinterpretq_u64_f32(l_value_89), vreinterpretq_u64_f32(vextq_f32(l_value_01, l_value_01, 2))));
  l_value_3 = vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_23), vreinterpretq_u64_f32(l_value_45)));
  l_value_4 = vreinterpretq_f32_u64(vtrn2q_u64(vreinterpretq_u64_f32(l_value_67), vreinterpretq_u64_f32(l_value_89)));
}

static void demod_QAM1024_neon(log_likelihood_ratio* llr, const cf_t* symbol, const float* noise_var)
{
  // Load symbols.
  float32x4_t symbols_0 = vld1q_f32(reinterpret_cast<const float*>(symbol + 0));
  float32x4_t symbols_1 = vld1q_f32(reinterpret_cast<const float*>(symbol + 2));
  float32x4_t symbols_2 = vld1q_f32(reinterpret_cast<const float*>(symbol + 4));
  float32x4_t symbols_3 = vld1q_f32(reinterpret_cast<const float*>(symbol + 6));

  // Load noise.
  float32x4_t noise_0 = vld1q_f32(noise_var);
  float32x4_t noise_1 = vld1q_f32(noise_var + 4);

  // Take the reciprocal of the noise variance.
  float32x4_t rcp_noise_0 = neon::safe_div(vdupq_n_f32(1.0f), noise_0);
  float32x4_t rcp_noise_1 = neon::safe_div(vdupq_n_f32(1.0f), noise_1);

  // Repeat noise values for real and imaginary parts.
  float32x4x2_t noise_rep_0  = vzipq_f32(rcp_noise_0, rcp_noise_0);
  float32x4_t   rcp_noise_0_ = noise_rep_0.val[0];
  float32x4_t   rcp_noise_1_ = noise_rep_0.val[1];
  float32x4x2_t noise_rep_1  = vzipq_f32(rcp_noise_1, rcp_noise_1);
  float32x4_t   rcp_noise_2_ = noise_rep_1.val[0];
  float32x4_t   rcp_noise_3_ = noise_rep_1.val[1];

  // Calculate the l_values of each pair of symbols.
  float32x4_t l_value_0;
  float32x4_t l_value_1;
  float32x4_t l_value_2;
  float32x4_t l_value_3;
  float32x4_t l_value_4;
  demod_QAM1024_neon_two_symbols(symbols_0, rcp_noise_0_, l_value_0, l_value_1, l_value_2, l_value_3, l_value_4);
  float32x4_t l_value_5;
  float32x4_t l_value_6;
  float32x4_t l_value_7;
  float32x4_t l_value_8;
  float32x4_t l_value_9;
  demod_QAM1024_neon_two_symbols(symbols_1, rcp_noise_1_, l_value_5, l_value_6, l_value_7, l_value_8, l_value_9);
  float32x4_t l_value_10;
  float32x4_t l_value_11;
  float32x4_t l_value_12;
  float32x4_t l_value_13;
  float32x4_t l_value_14;
  demod_QAM1024_neon_two_symbols(symbols_2, rcp_noise_2_, l_value_10, l_value_11, l_value_12, l_value_13, l_value_14);
  float32x4_t l_value_15;
  float32x4_t l_value_16;
  float32x4_t l_value_17;
  float32x4_t l_value_18;
  float32x4_t l_value_19;
  demod_QAM1024_neon_two_symbols(symbols_3, rcp_noise_3_, l_value_15, l_value_16, l_value_17, l_value_18, l_value_19);

  // Store 80 LLRs.
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 0),
           neon::quantize_f32(l_value_0, l_value_1, l_value_2, l_value_3, RANGE_LIMIT_FLOAT));
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 16),
           neon::quantize_f32(l_value_4, l_value_5, l_value_6, l_value_7, RANGE_LIMIT_FLOAT));
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 32),
           neon::quantize_f32(l_value_8, l_value_9, l_value_10, l_value_11, RANGE_LIMIT_FLOAT));
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 48),
           neon::quantize_f32(l_value_12, l_value_13, l_value_14, l_value_15, RANGE_LIMIT_FLOAT));
  vst1q_s8(reinterpret_cast<int8_t*>(llr + 64),
           neon::quantize_f32(l_value_16, l_value_17, l_value_18, l_value_19, RANGE_LIMIT_FLOAT));
}
#endif // __ARM_NEON

static log_likelihood_ratio demod_1024QAM_symbol_01(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_01, NOF_INTERVALS_01, SLOPE_01, INTERCEPT_01);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_1024QAM_symbol_23(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_23, NOF_INTERVALS_23, SLOPE_23, INTERCEPT_23);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_1024QAM_symbol_45(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_45, NOF_INTERVALS_45, SLOPE_45, INTERCEPT_45);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_1024QAM_symbol_67(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_67, NOF_INTERVALS_67, SLOPE_67, INTERCEPT_67);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

static log_likelihood_ratio demod_1024QAM_symbol_89(float value, float rcp_noise_var)
{
  float l_value = interval_function(value, rcp_noise_var, INTERVAL_WIDTH_89, NOF_INTERVALS_89, SLOPE_89, INTERCEPT_89);
  return log_likelihood_ratio::quantize(l_value, RANGE_LIMIT_FLOAT);
}

void ocudu::demodulate_soft_QAM1024(span<log_likelihood_ratio> llrs,
                                    span<const cf_t>           symbols,
                                    span<const float>          noise_vars)
{
#ifdef HAVE_AVX512
  // For AVX512, all the symbols are processed in batches of 16 symbols, including the remainder.
  mm512::demodulate(
      llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), LLR_SCALE, 10, demod_QAM1024_batch_avx512);
  return;
#endif // HAVE_AVX512

#ifdef __AVX2__
  // For AVX2, all the symbols are processed in batches of 8 symbols, including the remainder.
  mm256::demodulate<8, 10>(llrs.data(), symbols.data(), noise_vars.data(), symbols.size(), demod_QAM1024_batch_avx2);
  return;
#endif // __AVX2__

  const cf_t*           symbols_it   = symbols.begin();
  const float*          noise_it     = noise_vars.begin();
  log_likelihood_ratio* llr_it       = llrs.begin();
  std::size_t           symbol_index = 0;

#ifdef __ARM_NEON
  // For NEON, it generates 80 LLRs simultaneously. The input is read in batches of 8 symbols.
  for (std::size_t symbol_index_end = (symbols.size() / 8) * 8; symbol_index != symbol_index_end; symbol_index += 8) {
    demod_QAM1024_neon(llr_it, symbols_it, noise_it);

    llr_it += 80;
    symbols_it += 8;
    noise_it += 8;
  }
#endif // __ARM_NEON

  for (std::size_t symbol_index_end = symbols.size(); symbol_index != symbol_index_end; ++symbol_index) {
    //  Set all LLR to zero if the symbol is near zero.
    if (is_near_zero(*symbols_it)) {
      for (unsigned i_bit = 0; i_bit != 10; ++i_bit) {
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
    *llr_it++ = demod_1024QAM_symbol_01(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_01(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_23(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_23(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_45(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_45(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_67(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_67(std::imag(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_89(std::real(*symbols_it), rcp_noise);
    *llr_it++ = demod_1024QAM_symbol_89(std::imag(*symbols_it), rcp_noise);
    ++symbols_it;
    ++noise_it;
  }
}
