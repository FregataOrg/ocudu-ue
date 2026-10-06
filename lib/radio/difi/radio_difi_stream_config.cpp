// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_stream_config.h"
#include "fmt/base.h"
#include <arpa/inet.h>
#include <charconv>
#include <set>
#include <sstream>
#include <string_view>
#include <utility>

using namespace ocudu;

/// Parses a UDP port number. Prints the reason and returns std::nullopt if \p value is not one.
static std::optional<uint16_t> parse_udp_port(const std::string& value)
{
  static constexpr int MIN_PORT = 1;
  static constexpr int MAX_PORT = 65535;

  int        port      = 0;
  const auto end       = value.data() + value.size();
  const auto [ptr, ec] = std::from_chars(value.data(), end, port);
  if ((ec != std::errc()) || (ptr != end)) {
    fmt::print("Stream port '{}' is not a valid integer.\n", value);
    return std::nullopt;
  }
  if ((port < MIN_PORT) || (port > MAX_PORT)) {
    fmt::print("Stream port {} is out of valid range [{}, {}].\n", port, MIN_PORT, MAX_PORT);
    return std::nullopt;
  }

  return static_cast<uint16_t>(port);
}

std::optional<radio_difi_stream_config>
ocudu::parse_difi_stream_args(const std::string& args, const std::string& default_ip, uint16_t default_port)
{
  radio_difi_stream_config config = {default_ip, default_port};

  if (args.empty()) {
    return config;
  }

  std::istringstream ss(args);
  std::string        token;

  while (std::getline(ss, token, ',')) {
    // Skip empty tokens caused by trailing commas.
    if (token.empty()) {
      continue;
    }

    const auto eq = token.find('=');
    if (eq == std::string::npos) {
      fmt::print("Stream argument '{}' is malformed, expected key=value.\n", token);
      return std::nullopt;
    }

    const std::string key = token.substr(0, eq);
    const std::string val = token.substr(eq + 1);

    if (key == "ip") {
      // Validate as a dotted-decimal IPv4 address.
      struct in_addr addr = {};
      if (inet_pton(AF_INET, val.c_str(), &addr) != 1) {
        fmt::print("Invalid IP address '{}' in stream arguments.\n", val);
        return std::nullopt;
      }
      config.ip = val;

    } else if (key == "port") {
      const std::optional<uint16_t> port = parse_udp_port(val);
      if (!port.has_value()) {
        return std::nullopt;
      }
      config.port = *port;

    } else {
      fmt::print("Unknown stream argument key '{}'.\n", key);
      return std::nullopt;
    }
  }

  return config;
}

/// \brief Splits a device argument token into its key and value, with surrounding whitespace removed.
///
/// Device arguments may be folded across lines in the configuration file. Returns std::nullopt if the token has no '='.
static std::optional<std::pair<std::string, std::string>> split_device_arg(const std::string& token)
{
  static constexpr std::string_view WHITESPACE = " \t\n";

  const auto eq = token.find('=');
  if (eq == std::string::npos) {
    return std::nullopt;
  }

  std::string key   = token.substr(0, eq);
  std::string value = token.substr(eq + 1);
  key.erase(0, key.find_first_not_of(WHITESPACE));
  key.erase(key.find_last_not_of(WHITESPACE) + 1);
  value.erase(0, value.find_first_not_of(WHITESPACE));
  value.erase(value.find_last_not_of(WHITESPACE) + 1);
  return std::make_pair(std::move(key), std::move(value));
}

std::optional<difi_iq_byte_order> ocudu::parse_difi_iq_byte_order(const std::string& device_args)
{
  static constexpr std::string_view IQ_BYTE_ORDER_KEY = "iq_byte_order";

  std::istringstream ss(device_args);
  std::string        token;
  while (std::getline(ss, token, ',')) {
    const auto arg = split_device_arg(token);
    if (!arg.has_value() || (arg->first != IQ_BYTE_ORDER_KEY)) {
      continue;
    }

    const std::string& value = arg->second;
    if (value == "big") {
      return difi_iq_byte_order::big;
    }
    if (value == "little") {
      return difi_iq_byte_order::little;
    }
    fmt::print("Invalid DIFI {} '{}'. Valid values are 'big' and 'little'.\n", IQ_BYTE_ORDER_KEY, value);
    return std::nullopt;
  }

  return difi_iq_byte_order::big;
}

std::optional<unsigned> ocudu::parse_difi_pkt_samples(const std::string& device_args)
{
  static constexpr std::string_view PKT_SAMPLES_KEY = "pkt_samples";

  std::istringstream ss(device_args);
  std::string        token;
  while (std::getline(ss, token, ',')) {
    const auto arg = split_device_arg(token);
    if (!arg.has_value() || (arg->first != PKT_SAMPLES_KEY)) {
      continue;
    }

    const std::string& value = arg->second;
    unsigned           nof   = 0;
    const auto         end   = value.data() + value.size();
    const auto [ptr, ec]     = std::from_chars(value.data(), end, nof);
    if ((ec != std::errc()) || (ptr != end) || (nof == 0) || (nof > DIFI_MAX_PKT_SAMPLES)) {
      fmt::print("Invalid DIFI {} '{}'. Valid values are integers from 1 to {}.\n",
                 PKT_SAMPLES_KEY,
                 value,
                 DIFI_MAX_PKT_SAMPLES);
      return std::nullopt;
    }
    return nof;
  }

  return DIFI_DEFAULT_PKT_SAMPLES;
}

unsigned ocudu::count_difi_device_args(const std::string& device_args, std::string_view key_prefix)
{
  unsigned count = 0;

  std::istringstream ss(device_args);
  std::string        token;
  while (std::getline(ss, token, ',')) {
    const auto arg = split_device_arg(token);
    if (arg.has_value() && (std::string_view(arg->first).substr(0, key_prefix.size()) == key_prefix)) {
      ++count;
    }
  }

  return count;
}

std::optional<static_vector<uint16_t, RADIO_MAX_NOF_CHANNELS>>
ocudu::resolve_difi_channel_ports(const radio_configuration::stream& stream, uint16_t stream_port, unsigned stream_id)
{
  static_vector<uint16_t, RADIO_MAX_NOF_CHANNELS> ports;

  for (unsigned channel_id = 0, nof_channels = stream.channels.size(); channel_id != nof_channels; ++channel_id) {
    std::optional<uint16_t> port;

    std::istringstream ss(stream.channels[channel_id].args);
    std::string        token;
    while (std::getline(ss, token, ',')) {
      // Skip empty tokens caused by trailing commas.
      if (token.empty()) {
        continue;
      }

      const auto arg = split_device_arg(token);
      if (!arg.has_value()) {
        fmt::print("Channel argument '{}' is malformed, expected key=value.\n", token);
        return std::nullopt;
      }
      if (arg->first != "port") {
        fmt::print("Unknown channel argument key '{}'.\n", arg->first);
        return std::nullopt;
      }
      port = parse_udp_port(arg->second);
      if (!port.has_value()) {
        return std::nullopt;
      }
    }

    // The first channel falls back on the stream port, so a single-channel configuration needs no channel arguments.
    if (!port.has_value() && (channel_id == 0)) {
      port = stream_port;
    }
    if (!port.has_value()) {
      fmt::print("Channel {} of DIFI stream {} has no port, expected port=<number> in its arguments.\n",
                 channel_id,
                 stream_id);
      return std::nullopt;
    }

    ports.push_back(*port);
  }

  return ports;
}

bool ocudu::has_unique_difi_ports(span<const uint16_t> ports, std::string_view direction)
{
  std::set<uint16_t> seen;
  for (uint16_t port : ports) {
    if (!seen.insert(port).second) {
      fmt::print("DIFI {} port {} is used by more than one channel.\n", direction, port);
      return false;
    }
  }

  return true;
}
