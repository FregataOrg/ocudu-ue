// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <chrono>
#include <optional>
#include <string>

namespace ocudu {

/// Required multiple of the synchronous stream buffer sizes, in samples.
static constexpr unsigned bladerf_buffer_size_multiple = 1024;

/// [Implementation-defined] Maximum synchronous stream buffer size, in samples.
static constexpr unsigned bladerf_max_buffer_size = 1U << 20;

/// bladeRF device parameters parsed from the radio session arguments.
struct radio_bladerf_device_args {
  /// Serial number, or serial number prefix, of the device to open. Empty selects the first available device.
  std::string serial;
  /// Number of buffers of the synchronous stream interface.
  unsigned nof_buffers = 64;
  /// Size of each synchronous stream buffer in samples. It is a multiple of \ref bladerf_buffer_size_multiple.
  unsigned buffer_size = 8192;
  /// \brief Size of each synchronous transmit buffer in samples. It is a multiple of \ref bladerf_buffer_size_multiple.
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
/// \c buffer_size, \c tx_buffer_size, \c nof_transfers and \c timeout_ms. A repeated key takes the last value.
///
/// \param[in] args Radio session arguments.
/// \return The parsed arguments, or \c std::nullopt if the arguments are invalid. The cause is printed on failure.
std::optional<radio_bladerf_device_args> parse_radio_bladerf_device_args(const std::string& args);

} // namespace ocudu
