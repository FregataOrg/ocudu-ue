// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_device_args.h"
#include "radio_config_bladerf_validator.h"
#include "gtest/gtest.h"
#include <cmath>
#include <functional>
#include <limits>

using namespace ocudu;

namespace {

using source = radio_configuration::clock_sources::source;

radio_configuration::radio make_valid_config(unsigned nof_tx_channels = 1, unsigned nof_rx_channels = 1)
{
  radio_configuration::radio config = {};
  config.clock                      = {source::DEFAULT, source::DEFAULT};
  config.sampling_rate_Hz           = 23.04e6;
  config.otw_format                 = radio_configuration::over_the_wire_format::DEFAULT;
  config.tx_mode                    = radio_configuration::transmission_mode::continuous;
  config.log_level                  = ocudulog::basic_levels::warning;

  radio_configuration::stream tx_stream;
  for (unsigned i = 0; i != nof_tx_channels; ++i) {
    tx_stream.channels.push_back({.freq = {3.5e9, 0.0}, .gain_dB = 40.0, .args = ""});
  }
  radio_configuration::stream rx_stream;
  for (unsigned i = 0; i != nof_rx_channels; ++i) {
    rx_stream.channels.push_back({.freq = {3.5e9, 0.0}, .gain_dB = 40.0, .args = ""});
  }
  config.tx_streams.push_back(tx_stream);
  config.rx_streams.push_back(rx_stream);
  return config;
}

struct validator_case {
  const char*                                      name;
  std::function<void(radio_configuration::radio&)> mutate;
  bool                                             expected_valid;
};

const double nan_value = std::numeric_limits<double>::quiet_NaN();
const double inf_value = std::numeric_limits<double>::infinity();

const std::vector<validator_case> validator_cases = {
    {"default", [](auto&) {}, true},
    {"two_channels", [](auto& c) { c = make_valid_config(2, 2); }, true},
    {"asymmetric_channels", [](auto& c) { c = make_valid_config(1, 2); }, true},
    {"three_channels", [](auto& c) { c = make_valid_config(3, 3); }, false},
    {"internal_clock", [](auto& c) { c.clock.clock = source::INTERNAL; }, true},
    {"external_clock", [](auto& c) { c.clock.clock = source::EXTERNAL; }, false},
    {"gpsdo_clock", [](auto& c) { c.clock.clock = source::GPSDO; }, false},
    {"external_sync", [](auto& c) { c.clock.sync = source::EXTERNAL; }, false},
    {"gpsdo_sync", [](auto& c) { c.clock.sync = source::GPSDO; }, false},
    {"no_tx_stream", [](auto& c) { c.tx_streams.clear(); }, false},
    {"two_rx_streams", [](auto& c) { c.rx_streams.push_back(c.rx_streams.front()); }, false},
    {"no_tx_channels", [](auto& c) { c.tx_streams[0].channels.clear(); }, false},
    {"tx_stream_args", [](auto& c) { c.tx_streams[0].args = "a=1"; }, false},
    {"rx_channel_args", [](auto& c) { c.rx_streams[0].channels[0].args = "a=1"; }, false},
    {"tx_frequency_mismatch",
     [](auto& c) {
       c                                                    = make_valid_config(2, 1);
       c.tx_streams[0].channels[1].freq.center_frequency_Hz = 3.6e9;
     },
     false},
    {"rx_frequency_mismatch",
     [](auto& c) {
       c                                                    = make_valid_config(1, 2);
       c.rx_streams[0].channels[1].freq.center_frequency_Hz = 3.6e9;
     },
     false},
    {"tx_frequency_zero", [](auto& c) { c.tx_streams[0].channels[0].freq.center_frequency_Hz = 0.0; }, false},
    {"tx_frequency_negative", [](auto& c) { c.tx_streams[0].channels[0].freq.center_frequency_Hz = -3.5e9; }, false},
    {"tx_frequency_nan", [](auto& c) { c.tx_streams[0].channels[0].freq.center_frequency_Hz = nan_value; }, false},
    {"tx_frequency_inf", [](auto& c) { c.tx_streams[0].channels[0].freq.center_frequency_Hz = inf_value; }, false},
    {"lo_equal_to_center", [](auto& c) { c.tx_streams[0].channels[0].freq.lo_frequency_Hz = 3.5e9; }, true},
    {"lo_offset", [](auto& c) { c.tx_streams[0].channels[0].freq.lo_frequency_Hz = 3.4e9; }, false},
    {"gain_nan", [](auto& c) { c.rx_streams[0].channels[0].gain_dB = nan_value; }, false},
    {"gain_inf", [](auto& c) { c.tx_streams[0].channels[0].gain_dB = inf_value; }, false},
    {"srate_max", [](auto& c) { c.sampling_rate_Hz = 61.44e6; }, true},
    {"srate_above_max", [](auto& c) { c.sampling_rate_Hz = 61.44e6 + 1.0; }, false},
    {"srate_zero", [](auto& c) { c.sampling_rate_Hz = 0.0; }, false},
    {"srate_negative", [](auto& c) { c.sampling_rate_Hz = -23.04e6; }, false},
    {"srate_nan", [](auto& c) { c.sampling_rate_Hz = nan_value; }, false},
    {"srate_fractional", [](auto& c) { c.sampling_rate_Hz = 23.04e6 + 0.5; }, false},
    {"otw_sc16", [](auto& c) { c.otw_format = radio_configuration::over_the_wire_format::SC16; }, true},
    {"otw_sc12", [](auto& c) { c.otw_format = radio_configuration::over_the_wire_format::SC12; }, false},
    {"otw_sc8", [](auto& c) { c.otw_format = radio_configuration::over_the_wire_format::SC8; }, false},
    {"discontinuous_tx", [](auto& c) { c.tx_mode = radio_configuration::transmission_mode::discontinuous; }, false},
    {"same_port_tx", [](auto& c) { c.tx_mode = radio_configuration::transmission_mode::same_port; }, false},
    {"valid_device_args", [](auto& c) { c.args = "serial=abc,tx_buffer_size=2048"; }, true},
    {"invalid_device_args", [](auto& c) { c.args = "foo=1"; }, false},
};

class radio_bladerf_validator : public ::testing::TestWithParam<validator_case>
{};

} // namespace

TEST_P(radio_bladerf_validator, validates)
{
  const validator_case&      test_case = GetParam();
  radio_configuration::radio config    = make_valid_config();
  test_case.mutate(config);

  radio_config_bladerf_config_validator validator;
  ASSERT_EQ(validator.is_configuration_valid(config), test_case.expected_valid);
}

INSTANTIATE_TEST_SUITE_P(radio_bladerf_validator,
                         radio_bladerf_validator,
                         ::testing::ValuesIn(validator_cases),
                         [](const ::testing::TestParamInfo<validator_case>& param_info) {
                           return param_info.param.name;
                         });

TEST(radio_bladerf_device_args, defaults)
{
  auto args = parse_radio_bladerf_device_args("");
  ASSERT_TRUE(args.has_value());
  ASSERT_TRUE(args->get_device_identifier().empty());
  ASSERT_EQ(args->buffer_size, 8192);
  ASSERT_EQ(args->get_tx_buffer_size(), 8192);
  ASSERT_EQ(args->nof_buffers, 64);
  ASSERT_EQ(args->nof_transfers, 32);
  ASSERT_EQ(args->timeout, std::chrono::milliseconds(1000));
}

TEST(radio_bladerf_device_args, all_keys)
{
  auto args = parse_radio_bladerf_device_args(
      "serial=abc123,buffer_size=4096,tx_buffer_size=2048,nof_buffers=16,nof_transfers=8,timeout_ms=50");
  ASSERT_TRUE(args.has_value());
  ASSERT_EQ(args->get_device_identifier(), "*:serial=abc123");
  ASSERT_EQ(args->buffer_size, 4096);
  ASSERT_EQ(args->get_tx_buffer_size(), 2048);
  ASSERT_EQ(args->nof_buffers, 16);
  ASSERT_EQ(args->nof_transfers, 8);
  ASSERT_EQ(args->timeout, std::chrono::milliseconds(50));
}

TEST(radio_bladerf_device_args, tx_buffer_size_defaults_to_buffer_size)
{
  auto args = parse_radio_bladerf_device_args("buffer_size=4096");
  ASSERT_TRUE(args.has_value());
  ASSERT_EQ(args->get_tx_buffer_size(), 4096);
}

TEST(radio_bladerf_device_args, trailing_comma_and_repeated_key)
{
  auto args = parse_radio_bladerf_device_args("serial=a,serial=b,");
  ASSERT_TRUE(args.has_value());
  ASSERT_EQ(args->serial, "b");
}

TEST(radio_bladerf_device_args, invalid)
{
  for (const char* invalid : {"serial",
                              "serial=",
                              "=5",
                              "unknown=1",
                              "buffer_size=0",
                              "buffer_size=1000",
                              "buffer_size=+1024",
                              "buffer_size= 1024",
                              "buffer_size=1024x",
                              "buffer_size=2097152",
                              "buffer_size=99999999999",
                              "tx_buffer_size=0",
                              "tx_buffer_size=1000",
                              "nof_transfers=64",
                              "nof_buffers=8,nof_transfers=8",
                              "timeout_ms=-1",
                              "timeout_ms=0"}) {
    ASSERT_FALSE(parse_radio_bladerf_device_args(invalid).has_value()) << "args='" << invalid << "'";
  }
}
