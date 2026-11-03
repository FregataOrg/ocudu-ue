// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/support/error_handling.h"
#include <chrono>
#include <optional>
#include <string>

namespace ocudu {

/// bladeRF device parameters parsed from the radio session arguments.
struct radio_bladerf_device_args {
  /// Serial number, or serial number prefix, of the device to open. Empty selects the first available device.
  std::string serial;
  /// Number of buffers of the synchronous stream interface.
  unsigned nof_buffers = 64;
  /// Size of each synchronous stream buffer in samples. It must be a multiple of 1024.
  unsigned buffer_size = 8192;
  /// \brief Size of each synchronous transmit buffer in samples. It must be a multiple of 1024.
  ///
  /// The library sends a transmit buffer to the device once it is full, so smaller buffers reduce the transmit latency.
  /// Zero selects \c buffer_size.
  unsigned tx_buffer_size = 0;
  /// Number of USB transfers in flight.
  unsigned nof_transfers = 32;
  /// Timeout of the synchronous transmit and receive calls.
  std::chrono::milliseconds timeout = std::chrono::milliseconds(1000);

  /// Returns the transmit buffer size in samples.
  unsigned get_tx_buffer_size() const { return tx_buffer_size == 0 ? buffer_size : tx_buffer_size; }

  /// Returns the libbladeRF device identifier string.
  std::string get_device_identifier() const { return serial.empty() ? std::string() : "*:serial=" + serial; }
};

/// \brief Parses the bladeRF radio session arguments.
///
/// The arguments are a comma-separated list of \c key=value pairs. Valid keys are \c serial, \c nof_buffers,
/// \c buffer_size, \c tx_buffer_size, \c nof_transfers and \c timeout_ms.
///
/// \param[in] args Radio session arguments.
/// \return The parsed arguments, or \c std::nullopt if the arguments are invalid. The cause is printed on failure.
inline std::optional<radio_bladerf_device_args> parse_radio_bladerf_device_args(const std::string& args)
{
  radio_bladerf_device_args result;

  // Parses a strictly positive integer. Returns zero on failure.
  auto parse_unsigned = [](const std::string& value) -> unsigned {
    if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos || value.size() > 9) {
      return 0;
    }
    return static_cast<unsigned>(std::stoul(value));
  };

  std::string::size_type pos = 0;
  while (pos < args.size()) {
    std::string::size_type end = args.find(',', pos);
    if (end == std::string::npos) {
      end = args.size();
    }
    std::string token = args.substr(pos, end - pos);
    pos               = end + 1;

    // Tolerate empty tokens, for example from a trailing comma.
    if (token.empty()) {
      continue;
    }

    std::string::size_type eq = token.find('=');
    if (eq == std::string::npos) {
      fmt::println("Invalid bladeRF argument '{}'. Expected key=value.", token);
      return std::nullopt;
    }
    std::string key   = token.substr(0, eq);
    std::string value = token.substr(eq + 1);

    if (key == "serial") {
      if (value.empty()) {
        fmt::println("The bladeRF serial argument cannot be empty.");
        return std::nullopt;
      }
      result.serial = value;
      continue;
    }

    unsigned number = parse_unsigned(value);
    if (number == 0) {
      fmt::println("Invalid value '{}' for bladeRF argument '{}'. Expected a positive integer.", value, key);
      return std::nullopt;
    }

    if (key == "nof_buffers") {
      result.nof_buffers = number;
    } else if (key == "buffer_size") {
      if (number % 1024 != 0) {
        fmt::println("The bladeRF buffer size (i.e., {}) must be a multiple of 1024.", number);
        return std::nullopt;
      }
      result.buffer_size = number;
    } else if (key == "tx_buffer_size") {
      if (number % 1024 != 0) {
        fmt::println("The bladeRF transmit buffer size (i.e., {}) must be a multiple of 1024.", number);
        return std::nullopt;
      }
      result.tx_buffer_size = number;
    } else if (key == "nof_transfers") {
      result.nof_transfers = number;
    } else if (key == "timeout_ms") {
      result.timeout = std::chrono::milliseconds(number);
    } else {
      fmt::println("Unknown bladeRF argument '{}'.", key);
      return std::nullopt;
    }
  }

  if (result.nof_transfers >= result.nof_buffers) {
    fmt::println("The number of bladeRF transfers (i.e., {}) must be smaller than the number of buffers (i.e., {}).",
                 result.nof_transfers,
                 result.nof_buffers);
    return std::nullopt;
  }

  return result;
}

} // namespace ocudu
