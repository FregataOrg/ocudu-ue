// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_device_args.h"
#include "fmt/format.h"
#include <charconv>

using namespace ocudu;

/// Returns the strictly positive integer that \c value holds, or \c std::nullopt if it holds anything else.
static std::optional<unsigned> parse_positive_integer(const std::string& value)
{
  unsigned    number = 0;
  const char* end    = value.data() + value.size();
  auto [ptr, ec]     = std::from_chars(value.data(), end, number);
  if ((ec != std::errc()) || (ptr != end) || (number == 0)) {
    return std::nullopt;
  }
  return number;
}

/// Returns true if \c size is a valid synchronous stream buffer size. Otherwise, prints the cause and returns false.
static bool validate_buffer_size(unsigned size, const char* key)
{
  if ((size % bladerf_buffer_size_multiple != 0) || (size > bladerf_max_buffer_size)) {
    fmt::println("The bladeRF argument {} (i.e., {}) must be a multiple of {} not greater than {}.",
                 key,
                 size,
                 bladerf_buffer_size_multiple,
                 bladerf_max_buffer_size);
    return false;
  }
  return true;
}

std::optional<radio_bladerf_device_args> ocudu::parse_radio_bladerf_device_args(const std::string& args)
{
  radio_bladerf_device_args result;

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
    if ((eq == std::string::npos) || (eq == 0)) {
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

    std::optional<unsigned> number = parse_positive_integer(value);
    if (!number.has_value()) {
      fmt::println("Invalid value '{}' for bladeRF argument '{}'. Expected a positive integer.", value, key);
      return std::nullopt;
    }

    if (key == "nof_buffers") {
      result.nof_buffers = *number;
    } else if (key == "buffer_size") {
      if (!validate_buffer_size(*number, "buffer_size")) {
        return std::nullopt;
      }
      result.buffer_size = *number;
    } else if (key == "tx_buffer_size") {
      if (!validate_buffer_size(*number, "tx_buffer_size")) {
        return std::nullopt;
      }
      result.tx_buffer_size = *number;
    } else if (key == "nof_transfers") {
      result.nof_transfers = *number;
    } else if (key == "timeout_ms") {
      result.timeout = std::chrono::milliseconds(*number);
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
