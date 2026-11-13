// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_transmitter.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <chrono>
#include <cstdint>
#include <optional>
#include <vector>

struct bladerf;
struct bladerf_metadata;

namespace ocudu {

/// \brief Baseband gateway transmitter based on the bladeRF synchronous transmit interface.
///
/// The stream transmits a single continuous burst. It fills gaps between consecutive transmissions with zeros and
/// discards samples that overlap with already transmitted samples.
class radio_bladerf_tx_stream : public baseband_gateway_transmitter
{
public:
  /// Transmit stream parameters.
  struct stream_description {
    /// Stream identifier.
    unsigned stream_id;
    /// Number of channels.
    unsigned nof_channels;
    /// Maximum number of samples per channel in each synchronous transmit call.
    unsigned max_block_size;
    /// Timeout of each synchronous transmit call.
    std::chrono::milliseconds timeout;
  };

  /// Creates a transmit stream on an open device configured for synchronous transmission with metadata.
  radio_bladerf_tx_stream(::bladerf& device_, const stream_description& description, radio_event_notifier& notifier_);

  /// Stops the transmission, waits for any ongoing transmission to return and closes the burst.
  void stop();

  // See interface for documentation.
  void transmit(const baseband_gateway_buffer_reader&        data,
                const baseband_gateway_transmitter_metadata& metadata) override;

private:
  /// Notifies an event to the radio event notifier.
  void notify(radio_event_type type, std::optional<uint64_t> timestamp);

  /// \brief Writes the first \c nof_samples samples per channel of the transmit buffer to the device.
  ///
  /// \param[in]     nof_samples Number of samples per channel.
  /// \param[in,out] md          Transmit metadata. On success, the timestamp advances and the flags are cleared.
  /// \return True on success, otherwise false.
  bool transmit_block(unsigned nof_samples, bladerf_metadata& md);

  /// Writes \c nof_samples zero samples per channel after the last transmitted sample. Returns true on success.
  bool transmit_zeros(uint64_t nof_samples);

  /// bladeRF device.
  ::bladerf& device;
  /// Stream identifier.
  unsigned stream_id;
  /// Number of channels.
  unsigned nof_channels;
  /// Maximum number of samples per channel in each synchronous transmit call.
  unsigned max_block_size;
  /// Timeout of each synchronous transmit call.
  std::chrono::milliseconds timeout;
  /// Radio event notifier.
  radio_event_notifier& notifier;
  /// Whether the burst is open.
  bool in_burst = false;
  /// Timestamp following the last transmitted sample.
  baseband_gateway_timestamp next_timestamp = 0;
  /// Interleaved SC16 Q11 transmit buffer.
  std::vector<int16_t> buffer;
  /// Stop control.
  rt_stop_event_source stop_control;
};

} // namespace ocudu
