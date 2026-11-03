// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_device_args.h"
#include "radio_bladerf_sample_conversion.h"
#include "radio_config_bladerf_validator.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_dynamic.h"
#include "gtest/gtest.h"
#include <random>

using namespace ocudu;

namespace {

radio_configuration::radio make_valid_config(unsigned nof_channels)
{
  radio_configuration::radio config = {};
  config.clock                      = {radio_configuration::clock_sources::source::DEFAULT,
                                       radio_configuration::clock_sources::source::DEFAULT};
  config.sampling_rate_Hz           = 23.04e6;
  config.otw_format                 = radio_configuration::over_the_wire_format::DEFAULT;
  config.tx_mode                    = radio_configuration::transmission_mode::continuous;
  config.log_level                  = ocudulog::basic_levels::warning;

  radio_configuration::stream stream;
  for (unsigned i = 0; i != nof_channels; ++i) {
    stream.channels.push_back({.freq = {3.5e9, 0.0}, .gain_dB = 40.0, .args = ""});
  }
  config.tx_streams.push_back(stream);
  config.rx_streams.push_back(stream);
  return config;
}

} // namespace

TEST(radio_bladerf, sample_conversion_round_trip)
{
  std::mt19937                       rgen(1234);
  std::uniform_int_distribution<int> dist(-2048, 2047);

  for (unsigned nof_channels : {1U, 2U}) {
    static constexpr unsigned       nof_samples = 1000;
    static constexpr unsigned       offset      = 13;
    baseband_gateway_buffer_dynamic tx_buffer(nof_channels, nof_samples);
    baseband_gateway_buffer_dynamic rx_buffer(nof_channels, nof_samples);

    // Q11 values scaled to full scale are exactly representable after the round trip.
    for (unsigned ch = 0; ch != nof_channels; ++ch) {
      for (ci16_t& sample : tx_buffer[ch]) {
        sample = {static_cast<int16_t>(dist(rgen) * 16), static_cast<int16_t>(dist(rgen) * 16)};
      }
    }

    unsigned             nof_converted = nof_samples - offset;
    std::vector<int16_t> interleaved(2 * nof_converted * nof_channels);
    convert_ci16_to_bladerf_q11(interleaved, tx_buffer.get_reader(), offset, nof_converted);

    // Check the interleaving layout and the range.
    for (unsigned i = 0; i != nof_converted; ++i) {
      for (unsigned ch = 0; ch != nof_channels; ++ch) {
        ASSERT_EQ(interleaved[2 * (i * nof_channels + ch)], tx_buffer[ch][offset + i].real() >> 4);
        ASSERT_EQ(interleaved[2 * (i * nof_channels + ch) + 1], tx_buffer[ch][offset + i].imag() >> 4);
      }
    }

    convert_bladerf_q11_to_ci16(rx_buffer.get_writer(), offset, interleaved, nof_converted);
    for (unsigned ch = 0; ch != nof_channels; ++ch) {
      for (unsigned i = offset; i != nof_samples; ++i) {
        ASSERT_EQ(rx_buffer[ch][i], tx_buffer[ch][i]) << "channel=" << ch << " sample=" << i;
      }
    }
  }
}

TEST(radio_bladerf, sample_conversion_full_range)
{
  std::mt19937                       rgen(5678);
  std::uniform_int_distribution<int> dist(INT16_MIN, INT16_MAX);

  // Lengths cover only the scalar tail, exact SIMD blocks and blocks followed by a tail.
  for (unsigned nof_channels : {1U, 2U, 3U}) {
    for (unsigned nof_samples : {1U, 3U, 4U, 7U, 8U, 9U, 16U, 37U, 1000U}) {
      static constexpr unsigned offset = 5;

      // Transmit: any 16-bit value, compared against an arithmetic shift right.
      baseband_gateway_buffer_dynamic tx_buffer(nof_channels, offset + nof_samples);
      for (unsigned ch = 0; ch != nof_channels; ++ch) {
        for (ci16_t& sample : tx_buffer[ch]) {
          sample = {static_cast<int16_t>(dist(rgen)), static_cast<int16_t>(dist(rgen))};
        }
        tx_buffer[ch][offset] = {INT16_MIN, INT16_MAX};
      }
      std::vector<int16_t> interleaved(2 * nof_samples * nof_channels);
      convert_ci16_to_bladerf_q11(interleaved, tx_buffer.get_reader(), offset, nof_samples);
      for (unsigned i = 0; i != nof_samples; ++i) {
        for (unsigned ch = 0; ch != nof_channels; ++ch) {
          ci16_t in = tx_buffer[ch][offset + i];
          ASSERT_EQ(interleaved[2 * (i * nof_channels + ch)], static_cast<int16_t>(in.real() >> 4))
              << "nof_channels=" << nof_channels << " nof_samples=" << nof_samples << " i=" << i << " ch=" << ch;
          ASSERT_EQ(interleaved[2 * (i * nof_channels + ch) + 1], static_cast<int16_t>(in.imag() >> 4))
              << "nof_channels=" << nof_channels << " nof_samples=" << nof_samples << " i=" << i << " ch=" << ch;
        }
      }

      // Receive: Q11 values, compared against a product by 16. Samples outside the converted range stay untouched.
      std::uniform_int_distribution<int> q11(-2048, 2047);
      std::vector<int16_t>               rx_interleaved(2 * nof_samples * nof_channels);
      for (int16_t& value : rx_interleaved) {
        value = static_cast<int16_t>(q11(rgen));
      }
      baseband_gateway_buffer_dynamic rx_buffer(nof_channels, offset + nof_samples);
      for (unsigned ch = 0; ch != nof_channels; ++ch) {
        for (ci16_t& sample : rx_buffer[ch]) {
          sample = {1, -1};
        }
      }
      convert_bladerf_q11_to_ci16(rx_buffer.get_writer(), offset, rx_interleaved, nof_samples);
      for (unsigned ch = 0; ch != nof_channels; ++ch) {
        for (unsigned i = 0; i != offset; ++i) {
          ASSERT_EQ(rx_buffer[ch][i], ci16_t(1, -1)) << "Sample before the offset overwritten at " << i;
        }
        for (unsigned i = 0; i != nof_samples; ++i) {
          ci16_t expected = {static_cast<int16_t>(rx_interleaved[2 * (i * nof_channels + ch)] * 16),
                             static_cast<int16_t>(rx_interleaved[2 * (i * nof_channels + ch) + 1] * 16)};
          ASSERT_EQ(rx_buffer[ch][offset + i], expected)
              << "nof_channels=" << nof_channels << " nof_samples=" << nof_samples << " i=" << i << " ch=" << ch;
        }
      }
    }
  }
}

TEST(radio_bladerf, sample_conversion_full_scale)
{
  baseband_gateway_buffer_dynamic tx_buffer(1, 2);
  tx_buffer[0][0] = {INT16_MAX, INT16_MIN};
  tx_buffer[0][1] = {-1, 15};

  std::vector<int16_t> interleaved(4);
  convert_ci16_to_bladerf_q11(interleaved, tx_buffer.get_reader(), 0, 2);
  ASSERT_EQ(interleaved, (std::vector<int16_t>{2047, -2048, -1, 0}));
}

TEST(radio_bladerf, device_args)
{
  auto args = parse_radio_bladerf_device_args("");
  ASSERT_TRUE(args.has_value());
  ASSERT_TRUE(args->get_device_identifier().empty());

  args = parse_radio_bladerf_device_args("serial=abc123,buffer_size=4096,nof_buffers=16,nof_transfers=8,timeout_ms=50");
  ASSERT_TRUE(args.has_value());
  ASSERT_EQ(args->get_device_identifier(), "*:serial=abc123");
  ASSERT_EQ(args->buffer_size, 4096);
  ASSERT_EQ(args->nof_buffers, 16);
  ASSERT_EQ(args->nof_transfers, 8);
  ASSERT_EQ(args->timeout, std::chrono::milliseconds(50));

  ASSERT_EQ(args->get_tx_buffer_size(), 4096);

  args = parse_radio_bladerf_device_args("tx_buffer_size=2048");
  ASSERT_TRUE(args.has_value());
  ASSERT_EQ(args->buffer_size, 8192);
  ASSERT_EQ(args->get_tx_buffer_size(), 2048);

  ASSERT_FALSE(parse_radio_bladerf_device_args("tx_buffer_size=1000").has_value());
  ASSERT_FALSE(parse_radio_bladerf_device_args("buffer_size=1000").has_value());
  ASSERT_FALSE(parse_radio_bladerf_device_args("nof_buffers=8,nof_transfers=8").has_value());
  ASSERT_FALSE(parse_radio_bladerf_device_args("unknown=1").has_value());
  ASSERT_FALSE(parse_radio_bladerf_device_args("serial").has_value());
  ASSERT_FALSE(parse_radio_bladerf_device_args("timeout_ms=-1").has_value());
}

TEST(radio_bladerf, validator)
{
  radio_config_bladerf_config_validator validator;

  ASSERT_TRUE(validator.is_configuration_valid(make_valid_config(1)));
  ASSERT_TRUE(validator.is_configuration_valid(make_valid_config(2)));
  ASSERT_FALSE(validator.is_configuration_valid(make_valid_config(3)));

  auto config             = make_valid_config(1);
  config.sampling_rate_Hz = 122.88e6;
  ASSERT_FALSE(validator.is_configuration_valid(config));

  config            = make_valid_config(1);
  config.otw_format = radio_configuration::over_the_wire_format::SC12;
  ASSERT_FALSE(validator.is_configuration_valid(config));

  config         = make_valid_config(1);
  config.tx_mode = radio_configuration::transmission_mode::discontinuous;
  ASSERT_FALSE(validator.is_configuration_valid(config));

  config             = make_valid_config(1);
  config.clock.clock = radio_configuration::clock_sources::source::EXTERNAL;
  ASSERT_FALSE(validator.is_configuration_valid(config));

  config                                                    = make_valid_config(2);
  config.rx_streams[0].channels[1].freq.center_frequency_Hz = 3.6e9;
  ASSERT_FALSE(validator.is_configuration_valid(config));

  config = make_valid_config(1);
  config.rx_streams.push_back(config.rx_streams.front());
  ASSERT_FALSE(validator.is_configuration_valid(config));
}
