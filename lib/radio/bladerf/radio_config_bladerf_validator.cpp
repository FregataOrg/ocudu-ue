// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_config_bladerf_validator.h"
#include "radio_bladerf_device_args.h"
#include "fmt/format.h"
#include <cmath>

using namespace ocudu;

/// Maximum number of channels per direction of a bladeRF 2.0 device.
static constexpr unsigned BLADERF_MAX_NOF_CHANNELS = 2;

/// Maximum sampling rate in Hz without the 8-bit oversampling mode.
static constexpr double BLADERF_MAX_SRATE_HZ = 61.44e6;

static bool validate_clock_sources(const radio_configuration::clock_sources& sources)
{
  using source = radio_configuration::clock_sources::source;

  if ((sources.clock != source::DEFAULT) && (sources.clock != source::INTERNAL)) {
    fmt::println("The bladeRF radio only supports the internal clock source.");
    return false;
  }

  if ((sources.sync != source::DEFAULT) && (sources.sync != source::INTERNAL)) {
    fmt::println("The bladeRF radio only supports the internal sync source.");
    return false;
  }

  return true;
}

static bool validate_stream(const radio_configuration::stream& stream, bool is_tx)
{
  const char* dir = is_tx ? "TX" : "RX";

  if (stream.channels.empty() || (stream.channels.size() > BLADERF_MAX_NOF_CHANNELS)) {
    fmt::println("The bladeRF {} stream must have between one and {} channels.", dir, BLADERF_MAX_NOF_CHANNELS);
    return false;
  }

  if (!stream.args.empty()) {
    fmt::println("The bladeRF radio does not support {} stream arguments.", dir);
    return false;
  }

  for (const radio_configuration::channel& channel : stream.channels) {
    if (!std::isnormal(channel.freq.center_frequency_Hz) || (channel.freq.center_frequency_Hz < 0.0)) {
      fmt::println("The {} center frequency must be positive and finite.", dir);
      return false;
    }

    if ((channel.freq.lo_frequency_Hz != 0.0) && (channel.freq.lo_frequency_Hz != channel.freq.center_frequency_Hz)) {
      fmt::println("The bladeRF radio does not support LO frequency offsets.");
      return false;
    }

    // All channels of the same direction share the local oscillator.
    if (channel.freq.center_frequency_Hz != stream.channels.front().freq.center_frequency_Hz) {
      fmt::println("All bladeRF {} channels must have the same center frequency.", dir);
      return false;
    }

    if (!std::isfinite(channel.gain_dB)) {
      fmt::println("The {} gain must be finite.", dir);
      return false;
    }

    if (!channel.args.empty()) {
      fmt::println("The bladeRF radio does not support {} channel arguments.", dir);
      return false;
    }
  }

  return true;
}

bool radio_config_bladerf_config_validator::is_configuration_valid(const radio_configuration::radio& config) const
{
  if (!validate_clock_sources(config.clock)) {
    return false;
  }

  if ((config.tx_streams.size() != 1) || (config.rx_streams.size() != 1)) {
    fmt::println("The bladeRF radio requires exactly one transmit and one receive stream.");
    return false;
  }

  if (!validate_stream(config.tx_streams.front(), true) || !validate_stream(config.rx_streams.front(), false)) {
    return false;
  }

  if (!std::isnormal(config.sampling_rate_Hz) || (config.sampling_rate_Hz < 0.0) ||
      (config.sampling_rate_Hz > BLADERF_MAX_SRATE_HZ)) {
    fmt::println("The bladeRF sampling rate must be positive and not greater than {:.2f} MHz.",
                 BLADERF_MAX_SRATE_HZ / 1e6);
    return false;
  }

  if (config.sampling_rate_Hz != std::round(config.sampling_rate_Hz)) {
    fmt::println("The bladeRF sampling rate must be an integer number of Hz.");
    return false;
  }

  if ((config.otw_format != radio_configuration::over_the_wire_format::DEFAULT) &&
      (config.otw_format != radio_configuration::over_the_wire_format::SC16)) {
    fmt::println("The bladeRF radio only supports the sc16 over-the-wire format.");
    return false;
  }

  if (config.tx_mode != radio_configuration::transmission_mode::continuous) {
    fmt::println("The bladeRF radio only supports the continuous transmission mode.");
    return false;
  }

  if (!parse_radio_bladerf_device_args(config.args).has_value()) {
    return false;
  }

  return true;
}
