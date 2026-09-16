// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Tests the SIMD LLR scaling functions used by the LDPC decoder against a scalar reference.
///
/// The test scales all the possible 8-bit input values with the scaling factor and maximum value used by the LDPC
/// decoder. The result is compared with the scaling of the generic LDPC decoder, that is, rounding to the nearest
/// integer with halfway cases away from zero.

#include "support/compare_sequences.h"
#include "ocudu/phy/upper/log_likelihood_ratio.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numeric>

#ifdef __AVX2__
#include "avx2_support.h"
#endif // defined(__AVX2__)

#if defined(__AVX512F__) && defined(__AVX512BW__)
#include "avx512_support.h"
#endif // defined(__AVX512F__) && defined(__AVX512BW__)

#ifdef __ARM_NEON
#include "neon_support.h"
#endif // defined(__ARM_NEON)

using namespace ocudu;

namespace {

/// Scaling factor of the LDPC decoder normalized min-sum algorithm.
constexpr float scaling_factor = 0.8F;

/// Maximum absolute value to which the LDPC decoder applies the scaling.
constexpr uint8_t max = log_likelihood_ratio::max().to_value_type();

/// Number of possible 8-bit values.
constexpr unsigned nof_values = 256;

/// Creates all the possible 8-bit values, from -128 to 127.
[[maybe_unused]] std::array<int8_t, nof_values> create_input()
{
  std::array<int8_t, nof_values> input;
  std::iota(input.begin(), input.end(), std::numeric_limits<int8_t>::min());
  return input;
}

/// \brief Scales the input as the generic LDPC decoder does.
///
/// Values larger than the maximum in absolute value are forwarded unaltered.
[[maybe_unused]] std::array<int8_t, nof_values> create_expected(const std::array<int8_t, nof_values>& input)
{
  std::array<int8_t, nof_values> expected;
  std::transform(input.begin(), input.end(), expected.begin(), [](int8_t value) {
    if (std::abs(value) > max) {
      return value;
    }
    return static_cast<int8_t>(std::round(static_cast<float>(value) * scaling_factor));
  });
  return expected;
}

} // namespace

#ifdef __AVX2__
TEST(LdpcScale, Avx2)
{
  std::array<int8_t, nof_values> input = create_input();

  std::array<int8_t, nof_values> output;
  for (unsigned i_block = 0, nof_blocks = nof_values / sizeof(__m256i); i_block != nof_blocks; ++i_block) {
    __m256i input_epi8  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input.data()) + i_block);
    __m256i output_epi8 = mm256::scale_epi8(input_epi8, scaling_factor, max);
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(output.data()) + i_block, output_epi8);
  }

  std::array<int8_t, nof_values> expected = create_expected(input);
  error_type<std::string>        result   = compare_sequences(span<const int8_t>(output), span<const int8_t>(expected));
  ASSERT_TRUE(result.has_value()) << result.error();
}
#endif // defined(__AVX2__)

#if defined(__AVX512F__) && defined(__AVX512BW__)
TEST(LdpcScale, Avx512)
{
  std::array<int8_t, nof_values> input = create_input();

  std::array<int8_t, nof_values> output;
  for (unsigned i_block = 0, nof_blocks = nof_values / sizeof(__m512i); i_block != nof_blocks; ++i_block) {
    __m512i input_epi8  = _mm512_loadu_si512(reinterpret_cast<const __m512i*>(input.data()) + i_block);
    __m512i output_epi8 = mm512::scale_epi8(input_epi8, scaling_factor, max);
    _mm512_storeu_si512(reinterpret_cast<__m512i*>(output.data()) + i_block, output_epi8);
  }

  std::array<int8_t, nof_values> expected = create_expected(input);
  error_type<std::string>        result   = compare_sequences(span<const int8_t>(output), span<const int8_t>(expected));
  ASSERT_TRUE(result.has_value()) << result.error();
}
#endif // defined(__AVX512F__) && defined(__AVX512BW__)

#ifdef __ARM_NEON
TEST(LdpcScale, Neon)
{
  std::array<int8_t, nof_values> input = create_input();

  std::array<int8_t, nof_values> output;
  for (unsigned i_block = 0, nof_blocks = nof_values / sizeof(int8x16_t); i_block != nof_blocks; ++i_block) {
    int8x16_t input_s8  = vld1q_s8(input.data() + i_block * sizeof(int8x16_t));
    int8x16_t output_s8 = neon::scale_s8(input_s8, scaling_factor, max);
    vst1q_s8(output.data() + i_block * sizeof(int8x16_t), output_s8);
  }

  std::array<int8_t, nof_values> expected = create_expected(input);
  error_type<std::string>        result   = compare_sequences(span<const int8_t>(output), span<const int8_t>(expected));
  ASSERT_TRUE(result.has_value()) << result.error();
}
#endif // defined(__ARM_NEON)
