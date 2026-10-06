// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_stream_config.h"
#include "fmt/base.h"
#include <arpa/inet.h>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>

using namespace ocudu;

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
      int port = 0;
      try {
        std::size_t idx = 0;
        port            = std::stoi(val, &idx);
        if (idx != val.size()) {
          // stoi stopped early — trailing non-numeric characters.
          throw std::invalid_argument("trailing characters");
        }
      } catch (...) {
        fmt::print("Stream port '{}' is not a valid integer.\n", val);
        return std::nullopt;
      }
      if (port < 1 || port > 65535) {
        fmt::print("Stream port {} is out of valid range [1, 65535].\n", port);
        return std::nullopt;
      }
      config.port = static_cast<uint16_t>(port);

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
