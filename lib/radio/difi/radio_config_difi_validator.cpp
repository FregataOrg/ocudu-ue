// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_config_difi_validator.h"
#include "radio_difi_stream_config.h"
#include "fmt/base.h"
#include <cmath>

using namespace ocudu;

static bool validate_sampling_rate(double sampling_rate)
{
  if (!std::isnormal(sampling_rate)) {
    fmt::print("The sampling rate must be non-zero, NAN nor infinite.\n");
    return false;
  }

  if (sampling_rate < 0.0) {
    fmt::print("The sampling rate must be greater than zero.\n");
    return false;
  }

  return true;
}

static bool validate_otw_format(radio_configuration::over_the_wire_format otw_format)
{
  if (otw_format != radio_configuration::over_the_wire_format::DEFAULT &&
      otw_format != radio_configuration::over_the_wire_format::SC8 &&
      otw_format != radio_configuration::over_the_wire_format::SC16) {
    fmt::print("Only DEFAULT, SC8 and SC16 OTW formats are supported by the DIFI radio.\n");
    return false;
  }

  return true;
}

/// \brief Validates the streams of one direction and the ports of their channels.
///
/// \p default_ip and \p default_port apply where the stream arguments leave them out. \p direction, "transmit" or
/// "receive", labels the error messages.
static bool validate_streams(span<const radio_configuration::stream> streams,
                             const std::string&                      default_ip,
                             uint16_t                                default_port,
                             std::string_view                        direction)
{
  static_vector<uint16_t, RADIO_MAX_NOF_PORTS> ports;

  for (unsigned stream_id = 0, nof_streams = streams.size(); stream_id != nof_streams; ++stream_id) {
    const radio_configuration::stream& stream = streams[stream_id];

    if (stream.channels.empty()) {
      fmt::print("Every DIFI {} stream needs at least one channel.\n", direction);
      return false;
    }

    const std::optional<radio_difi_stream_config> parsed =
        parse_difi_stream_args(stream.args, default_ip, default_port);
    if (!parsed.has_value()) {
      return false;
    }

    const auto channel_ports = resolve_difi_channel_ports(stream, parsed->port, stream_id);
    if (!channel_ports.has_value()) {
      return false;
    }
    for (uint16_t port : *channel_ports) {
      ports.push_back(port);
    }
  }

  return has_unique_difi_ports(ports, direction);
}

static bool validate_addresses(const std::string& device_args)
{
  // Every port of the radio shares one address per direction and differs only by UDP port.
  for (std::string_view key : {"tx_addr", "rx_addr"}) {
    const unsigned nof_addr = count_difi_device_args(device_args, key);
    if (nof_addr > 1) {
      fmt::print("DIFI takes at most one {} for all ports, but {} were given.\n", key, nof_addr);
      return false;
    }
  }

  return true;
}

bool radio_config_difi_validator::is_configuration_valid(const radio_configuration::radio& config) const
{
  if (config.tx_streams.size() != config.rx_streams.size()) {
    fmt::print("Transmit and receive number of streams must be equal.\n");
    return false;
  }

  if (config.tx_streams.empty()) {
    fmt::print("At least one transmit and one receive stream must be configured.\n");
    return false;
  }

  // Default Tx: send to localhost:4991.
  if (!validate_streams(config.tx_streams, "127.0.0.1", 4991, "transmit")) {
    return false;
  }

  // Default Rx: bind on all interfaces, port 4992.
  if (!validate_streams(config.rx_streams, "0.0.0.0", 4992, "receive")) {
    return false;
  }

  if (!validate_sampling_rate(config.sampling_rate_Hz)) {
    return false;
  }

  if (!validate_otw_format(config.otw_format)) {
    return false;
  }

  if (!parse_difi_iq_byte_order(config.args).has_value()) {
    return false;
  }

  if (!parse_difi_pkt_samples(config.args).has_value()) {
    return false;
  }

  if (!validate_addresses(config.args)) {
    return false;
  }

  return true;
}
