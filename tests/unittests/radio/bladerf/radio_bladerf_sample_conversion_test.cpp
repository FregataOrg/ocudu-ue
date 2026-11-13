// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_sample_conversion.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h"
#include "gtest/gtest.h"
#include <random>
#include <tuple>

using namespace ocudu;

namespace {

/// Samples before and after the converted range, which the conversion must neither read nor write.
constexpr unsigned offset     = 5;
constexpr unsigned guard_size = 11;

/// Value of the guard samples in baseband buffers.
const ci16_t guard_sample = {1, -1};

/// Value of the guard components in interleaved buffers.
constexpr int16_t guard_component = 0x5a5a;

using conversion_params = std::tuple<unsigned, unsigned>;

class radio_bladerf_sample_conversion : public ::testing::TestWithParam<conversion_params>
{};

} // namespace

TEST_P(radio_bladerf_sample_conversion, transmit_matches_reference)
{
  const auto [nof_channels, nof_samples] = GetParam();
  std::mt19937                       rgen(nof_channels * 1000 + nof_samples);
  std::uniform_int_distribution<int> dist(INT16_MIN, INT16_MAX);

  // Any 16-bit value, with the extremes at the first converted sample.
  baseband_gateway_buffer_dynamic tx_buffer(nof_channels, offset + nof_samples + guard_size);
  for (unsigned ch = 0; ch != nof_channels; ++ch) {
    for (ci16_t& sample : tx_buffer[ch]) {
      sample = {static_cast<int16_t>(dist(rgen)), static_cast<int16_t>(dist(rgen))};
    }
    tx_buffer[ch][offset] = {INT16_MIN, INT16_MAX};
  }

  unsigned             nof_values = 2 * nof_samples * nof_channels;
  std::vector<int16_t> interleaved(nof_values + guard_size, guard_component);
  convert_ci16_to_bladerf_q11(
      span<int16_t>(interleaved).first(nof_values), tx_buffer.get_reader(), offset, nof_samples);

  for (unsigned i = 0; i != nof_samples; ++i) {
    for (unsigned ch = 0; ch != nof_channels; ++ch) {
      ci16_t in = tx_buffer[ch][offset + i];
      ASSERT_EQ(interleaved[2 * (i * nof_channels + ch)], static_cast<int16_t>(in.real() >> 4))
          << "i=" << i << " ch=" << ch;
      ASSERT_EQ(interleaved[2 * (i * nof_channels + ch) + 1], static_cast<int16_t>(in.imag() >> 4))
          << "i=" << i << " ch=" << ch;
    }
  }
  for (unsigned i = nof_values; i != interleaved.size(); ++i) {
    ASSERT_EQ(interleaved[i], guard_component) << "Destination overwritten after the converted range at " << i;
  }
}

TEST_P(radio_bladerf_sample_conversion, receive_matches_reference)
{
  const auto [nof_channels, nof_samples] = GetParam();
  std::mt19937                       rgen(nof_channels * 1000 + nof_samples + 1);
  std::uniform_int_distribution<int> q11(-2048, 2047);

  unsigned             nof_values = 2 * nof_samples * nof_channels;
  std::vector<int16_t> interleaved(nof_values);
  for (int16_t& value : interleaved) {
    value = static_cast<int16_t>(q11(rgen));
  }

  baseband_gateway_buffer_dynamic rx_buffer(nof_channels, offset + nof_samples + guard_size);
  for (unsigned ch = 0; ch != nof_channels; ++ch) {
    for (ci16_t& sample : rx_buffer[ch]) {
      sample = guard_sample;
    }
  }
  convert_bladerf_q11_to_ci16(rx_buffer.get_writer(), offset, interleaved, nof_samples);

  for (unsigned ch = 0; ch != nof_channels; ++ch) {
    for (unsigned i = 0; i != offset; ++i) {
      ASSERT_EQ(rx_buffer[ch][i], guard_sample) << "Sample before the offset overwritten at " << i << " ch=" << ch;
    }
    for (unsigned i = 0; i != nof_samples; ++i) {
      ci16_t expected = {static_cast<int16_t>(interleaved[2 * (i * nof_channels + ch)] * 16),
                         static_cast<int16_t>(interleaved[2 * (i * nof_channels + ch) + 1] * 16)};
      ASSERT_EQ(rx_buffer[ch][offset + i], expected) << "i=" << i << " ch=" << ch;
    }
    for (unsigned i = offset + nof_samples; i != rx_buffer.get_nof_samples(); ++i) {
      ASSERT_EQ(rx_buffer[ch][i], guard_sample) << "Sample after the converted range overwritten at " << i;
    }
  }
}

TEST_P(radio_bladerf_sample_conversion, round_trip_is_lossless_for_q11_values)
{
  const auto [nof_channels, nof_samples] = GetParam();
  std::mt19937                       rgen(nof_channels * 1000 + nof_samples + 2);
  std::uniform_int_distribution<int> q11(-2048, 2047);

  // Q11 values scaled to full scale are exactly representable after the round trip.
  baseband_gateway_buffer_dynamic tx_buffer(nof_channels, offset + nof_samples);
  for (unsigned ch = 0; ch != nof_channels; ++ch) {
    for (ci16_t& sample : tx_buffer[ch]) {
      sample = {static_cast<int16_t>(q11(rgen) * 16), static_cast<int16_t>(q11(rgen) * 16)};
    }
  }

  std::vector<int16_t> interleaved(2 * nof_samples * nof_channels);
  convert_ci16_to_bladerf_q11(interleaved, tx_buffer.get_reader(), offset, nof_samples);

  baseband_gateway_buffer_dynamic rx_buffer(nof_channels, offset + nof_samples);
  convert_bladerf_q11_to_ci16(rx_buffer.get_writer(), offset, interleaved, nof_samples);

  for (unsigned ch = 0; ch != nof_channels; ++ch) {
    for (unsigned i = offset; i != offset + nof_samples; ++i) {
      ASSERT_EQ(rx_buffer[ch][i], tx_buffer[ch][i]) << "i=" << i << " ch=" << ch;
    }
  }
}

// Lengths cover only the scalar tail, exact vector blocks and vector blocks followed by a tail.
INSTANTIATE_TEST_SUITE_P(radio_bladerf_sample_conversion,
                         radio_bladerf_sample_conversion,
                         ::testing::Combine(::testing::Values(1U, 2U, 3U),
                                            ::testing::Values(1U, 3U, 4U, 7U, 8U, 9U, 16U, 37U, 1000U)));

TEST(radio_bladerf_sample_conversion_full_scale, transmit_rounds_towards_minus_infinity)
{
  baseband_gateway_buffer_dynamic tx_buffer(1, 2);
  tx_buffer[0][0] = {INT16_MAX, INT16_MIN};
  tx_buffer[0][1] = {-1, 15};

  std::vector<int16_t> interleaved(4);
  convert_ci16_to_bladerf_q11(interleaved, tx_buffer.get_reader(), 0, 2);
  ASSERT_EQ(interleaved, (std::vector<int16_t>{2047, -2048, -1, 0}));
}
