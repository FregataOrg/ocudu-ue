// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_session_bladerf_impl.h"
#include "radio_bladerf_device_args.h"
#include <cmath>
#include <libbladeRF.h>

using namespace ocudu;

static bladerf_log_level to_bladerf_log_level(ocudulog::basic_levels level)
{
  switch (level) {
    case ocudulog::basic_levels::debug:
      return BLADERF_LOG_LEVEL_DEBUG;
    case ocudulog::basic_levels::info:
      return BLADERF_LOG_LEVEL_INFO;
    case ocudulog::basic_levels::warning:
      return BLADERF_LOG_LEVEL_WARNING;
    case ocudulog::basic_levels::error:
    case ocudulog::basic_levels::none:
    case ocudulog::basic_levels::LAST:
      break;
  }
  return BLADERF_LOG_LEVEL_ERROR;
}

static bladerf_channel to_bladerf_channel(unsigned channel_idx, bool is_tx)
{
  return is_tx ? BLADERF_CHANNEL_TX(channel_idx) : BLADERF_CHANNEL_RX(channel_idx);
}

radio_session_bladerf_impl::radio_session_bladerf_impl(const radio_configuration::radio& config,
                                                       radio_event_notifier&             notifier)
{
  std::optional<radio_bladerf_device_args> args = parse_radio_bladerf_device_args(config.args);
  if (!args.has_value()) {
    return;
  }

  bladerf_log_set_verbosity(to_bladerf_log_level(config.log_level));

  // Open the device.
  std::string device_id = args->get_device_identifier();
  int         status    = bladerf_open(&device, device_id.empty() ? nullptr : device_id.c_str());
  if (status != 0) {
    fmt::println("Error: failed to open bladeRF device '{}'. {}.", device_id, bladerf_strerror(status));
    device = nullptr;
    return;
  }

  // The information is only printed, so failed queries are tolerated and leave the zero-initialized values.
  char serial[BLADERF_SERIAL_LENGTH] = {};
  bladerf_get_serial(device, serial);
  struct bladerf_version fpga_version = {};
  bladerf_fpga_version(device, &fpga_version);
  fmt::println("Opened bladeRF {} with serial {} and FPGA version {}.",
               bladerf_get_board_name(device),
               serial,
               fpga_version.describe != nullptr ? fpga_version.describe : "unknown");

  const radio_configuration::stream& tx_stream = config.tx_streams.front();
  const radio_configuration::stream& rx_stream = config.rx_streams.front();
  nof_tx_channels                              = tx_stream.channels.size();
  nof_rx_channels                              = rx_stream.channels.size();

  if ((nof_tx_channels > bladerf_get_channel_count(device, BLADERF_TX)) ||
      (nof_rx_channels > bladerf_get_channel_count(device, BLADERF_RX))) {
    fmt::println("Error: the bladeRF device has {} TX and {} RX channels. Requested {} TX and {} RX channels.",
                 bladerf_get_channel_count(device, BLADERF_TX),
                 bladerf_get_channel_count(device, BLADERF_RX),
                 nof_tx_channels,
                 nof_rx_channels);
    return;
  }

  if (!configure_direction(tx_stream, config.sampling_rate_Hz, true) ||
      !configure_direction(rx_stream, config.sampling_rate_Hz, false)) {
    return;
  }

  // Configure the synchronous interfaces with metadata, which carry the sample timestamps.
  const auto stream_timeout_ms = static_cast<unsigned>(args->timeout.count());
  status                       = bladerf_sync_config(device,
                               nof_rx_channels == 1 ? BLADERF_RX_X1 : BLADERF_RX_X2,
                               BLADERF_FORMAT_SC16_Q11_META,
                               args->nof_buffers,
                               args->buffer_size,
                               args->nof_transfers,
                               stream_timeout_ms);
  if (status != 0) {
    fmt::println("Error: failed to configure the bladeRF receive stream. {}.", bladerf_strerror(status));
    return;
  }

  status = bladerf_sync_config(device,
                               nof_tx_channels == 1 ? BLADERF_TX_X1 : BLADERF_TX_X2,
                               BLADERF_FORMAT_SC16_Q11_META,
                               args->nof_buffers,
                               args->get_tx_buffer_size(),
                               args->nof_transfers,
                               stream_timeout_ms);
  if (status != 0) {
    fmt::println("Error: failed to configure the bladeRF transmit stream. {}.", bladerf_strerror(status));
    return;
  }

  // The timestamp counters only run while the channels are enabled.
  if (!enable_channels(true)) {
    return;
  }

  gateway = std::make_unique<radio_bladerf_baseband_gateway>(
      *device,
      notifier,
      radio_bladerf_tx_stream::stream_description{.stream_id      = 0,
                                                  .nof_channels   = nof_tx_channels,
                                                  .max_block_size = args->get_tx_buffer_size(),
                                                  .timeout        = args->timeout},
      radio_bladerf_rx_stream::stream_description{.stream_id      = 0,
                                                  .nof_channels   = nof_rx_channels,
                                                  .max_block_size = args->buffer_size,
                                                  .timeout        = args->timeout});

  state = states::SUCCESSFUL_INIT;
}

radio_session_bladerf_impl::~radio_session_bladerf_impl()
{
  if (device == nullptr) {
    return;
  }

  if (state.load() == states::SUCCESSFUL_INIT) {
    stop();
  }

  enable_channels(false);
  gateway.reset();
  bladerf_close(device);
  device = nullptr;
}

bool radio_session_bladerf_impl::configure_direction(const radio_configuration::stream& stream,
                                                     double                             srate_Hz,
                                                     bool                               is_tx)
{
  const char*     dir = is_tx ? "TX" : "RX";
  bladerf_channel ch0 = to_bladerf_channel(0, is_tx);

  bladerf_sample_rate requested_srate = static_cast<bladerf_sample_rate>(std::round(srate_Hz));
  bladerf_sample_rate actual_srate    = 0;
  int                 status          = bladerf_set_sample_rate(device, ch0, requested_srate, &actual_srate);
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF {} sampling rate to {} Hz. {}.",
                 dir,
                 requested_srate,
                 bladerf_strerror(status));
    return false;
  }
  // The timestamps assume the configured sampling rate, so any other rate gives timing and frequency errors.
  if (actual_srate != requested_srate) {
    fmt::println("Error: the bladeRF {} sampling rate is {} Hz instead of {} Hz.", dir, actual_srate, requested_srate);
    return false;
  }

  // The device clamps the analog filter bandwidth to its supported range.
  bladerf_bandwidth actual_bw = 0;
  status                      = bladerf_set_bandwidth(device, ch0, requested_srate, &actual_bw);
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF {} bandwidth. {}.", dir, bladerf_strerror(status));
    return false;
  }

  // All channels of a direction share the local oscillator.
  auto freq_Hz = static_cast<bladerf_frequency>(std::round(stream.channels.front().freq.center_frequency_Hz));
  status       = bladerf_set_frequency(device, ch0, freq_Hz);
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF {} frequency to {} Hz. {}.", dir, freq_Hz, bladerf_strerror(status));
    return false;
  }

  for (unsigned i_channel = 0, nof_channels = stream.channels.size(); i_channel != nof_channels; ++i_channel) {
    bladerf_channel ch = to_bladerf_channel(i_channel, is_tx);

    if (!is_tx) {
      status = bladerf_set_gain_mode(device, ch, BLADERF_GAIN_MGC);
      if (status != 0) {
        fmt::println("Error: failed to set the bladeRF RX gain mode. {}.", bladerf_strerror(status));
        return false;
      }
    }

    double gain_dB = stream.channels[i_channel].gain_dB;
    status         = bladerf_set_gain(device, ch, static_cast<bladerf_gain>(std::round(gain_dB)));
    if (status != 0) {
      fmt::println("Error: failed to set the bladeRF {} gain of channel {} to {} dB. {}.",
                   dir,
                   i_channel,
                   gain_dB,
                   bladerf_strerror(status));
      return false;
    }
  }

  fmt::println("bladeRF {}: {} channel(s), {:.3f} MHz, {:.2f} Msps, {:.2f} MHz bandwidth.",
               dir,
               stream.channels.size(),
               static_cast<double>(freq_Hz) / 1e6,
               static_cast<double>(actual_srate) / 1e6,
               static_cast<double>(actual_bw) / 1e6);

  return true;
}

bool radio_session_bladerf_impl::enable_channels(bool enable)
{
  if (channels_enabled == enable) {
    return true;
  }

  bool success = true;
  for (unsigned i_channel = 0; i_channel != nof_rx_channels; ++i_channel) {
    int status = bladerf_enable_module(device, to_bladerf_channel(i_channel, false), enable);
    if (status != 0) {
      fmt::println("Error: failed to {} bladeRF RX channel {}. {}.",
                   enable ? "enable" : "disable",
                   i_channel,
                   bladerf_strerror(status));
      success = false;
    }
  }
  for (unsigned i_channel = 0; i_channel != nof_tx_channels; ++i_channel) {
    int status = bladerf_enable_module(device, to_bladerf_channel(i_channel, true), enable);
    if (status != 0) {
      fmt::println("Error: failed to {} bladeRF TX channel {}. {}.",
                   enable ? "enable" : "disable",
                   i_channel,
                   bladerf_strerror(status));
      success = false;
    }
  }

  channels_enabled = enable;
  return success;
}

baseband_gateway_timestamp radio_session_bladerf_impl::read_current_time()
{
  bladerf_timestamp timestamp = 0;
  int               status    = bladerf_get_timestamp(device, BLADERF_RX, &timestamp);
  if (status != 0) {
    fmt::println("Error: failed to read the bladeRF timestamp. {}.", bladerf_strerror(status));
  }
  return timestamp;
}

void radio_session_bladerf_impl::start(baseband_gateway_timestamp init_time)
{
  if (state.load() != states::SUCCESSFUL_INIT) {
    fmt::println("Error: the bladeRF radio session is not initialized.");
    return;
  }

  gateway->get_rx_stream().start(init_time);
}

void radio_session_bladerf_impl::stop()
{
  states expected = states::SUCCESSFUL_INIT;
  if (!state.compare_exchange_strong(expected, states::STOP)) {
    fmt::println("Error: attempting to stop a non-initialized bladeRF radio session.");
    return;
  }

  gateway->get_rx_stream().stop();
  gateway->get_tx_stream().stop();
}

bool radio_session_bladerf_impl::set_tx_gain(unsigned port_idx, double gain_dB)
{
  if ((state.load() != states::SUCCESSFUL_INIT) || (port_idx >= nof_tx_channels)) {
    return false;
  }

  std::lock_guard<std::mutex> lock(control_mutex);
  int                         status =
      bladerf_set_gain(device, to_bladerf_channel(port_idx, true), static_cast<bladerf_gain>(std::round(gain_dB)));
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF TX gain. {}.", bladerf_strerror(status));
    return false;
  }
  return true;
}

bool radio_session_bladerf_impl::set_rx_gain(unsigned port_idx, double gain_dB)
{
  if ((state.load() != states::SUCCESSFUL_INIT) || (port_idx >= nof_rx_channels)) {
    return false;
  }

  std::lock_guard<std::mutex> lock(control_mutex);
  int                         status =
      bladerf_set_gain(device, to_bladerf_channel(port_idx, false), static_cast<bladerf_gain>(std::round(gain_dB)));
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF RX gain. {}.", bladerf_strerror(status));
    return false;
  }
  return true;
}

bool radio_session_bladerf_impl::set_tx_freq(unsigned stream_id, double center_freq_Hz)
{
  if ((state.load() != states::SUCCESSFUL_INIT) || (stream_id != 0) || !std::isnormal(center_freq_Hz)) {
    return false;
  }

  std::lock_guard<std::mutex> lock(control_mutex);
  int                         status = bladerf_set_frequency(
      device, to_bladerf_channel(0, true), static_cast<bladerf_frequency>(std::round(center_freq_Hz)));
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF TX frequency. {}.", bladerf_strerror(status));
    return false;
  }
  return true;
}

bool radio_session_bladerf_impl::set_rx_freq(unsigned stream_id, double center_freq_Hz)
{
  if ((state.load() != states::SUCCESSFUL_INIT) || (stream_id != 0) || !std::isnormal(center_freq_Hz)) {
    return false;
  }

  std::lock_guard<std::mutex> lock(control_mutex);
  int                         status = bladerf_set_frequency(
      device, to_bladerf_channel(0, false), static_cast<bladerf_frequency>(std::round(center_freq_Hz)));
  if (status != 0) {
    fmt::println("Error: failed to set the bladeRF RX frequency. {}.", bladerf_strerror(status));
    return false;
  }
  return true;
}
