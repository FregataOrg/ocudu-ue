// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/gateways/baseband/baseband_gateway_receiver.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/synchronization/stop_event.h"
#include <atomic>
#include <chrono>
#include <vector>

struct bladerf;

namespace ocudu {

/// Baseband gateway receiver based on the bladeRF synchronous receive interface.
class radio_bladerf_rx_stream : public baseband_gateway_receiver
{
public:
  /// Receive stream parameters.
  struct stream_description {
    /// Stream identifier.
    unsigned stream_id;
    /// Number of channels.
    unsigned nof_channels;
    /// Maximum number of samples per channel in each synchronous receive call.
    unsigned max_block_size;
    /// Timeout of each synchronous receive call.
    std::chrono::milliseconds timeout;
  };

  /// Creates a receive stream on an open device configured for synchronous reception with metadata.
  radio_bladerf_rx_stream(struct bladerf&           device_,
                          const stream_description& description,
                          radio_event_notifier&     notifier_);

  /// \brief Starts the reception.
  ///
  /// \param[in] init_time Timestamp of the first sample to receive. Zero receives from the current time.
  void start(baseband_gateway_timestamp init_time);

  /// Stops the reception and waits for any ongoing reception to return.
  void stop();

  // See interface for documentation.
  metadata receive(baseband_gateway_buffer_writer& data) override;

private:
  /// Notifies an event to the radio event notifier.
  void notify(radio_event_type type, std::optional<uint64_t> timestamp);

  /// \brief Fills \c data with zeros after a reception failure.
  ///
  /// \return The metadata with the timestamp that follows the last returned buffer, which keeps the timeline monotonic.
  metadata on_receive_failure(baseband_gateway_buffer_writer& data);

  /// bladeRF device.
  struct bladerf& device;
  /// Stream identifier.
  unsigned stream_id;
  /// Number of channels.
  unsigned nof_channels;
  /// Maximum number of samples per channel in each synchronous receive call.
  unsigned max_block_size;
  /// Timeout of each synchronous receive call.
  std::chrono::milliseconds timeout;
  /// Radio event notifier.
  radio_event_notifier& notifier;
  /// Timestamp of the first sample to receive after start. Zero if it is not pending.
  std::atomic<baseband_gateway_timestamp> pending_start_time = 0;
  /// Timestamp that follows the last returned sample. Zero before the first reception.
  baseband_gateway_timestamp next_timestamp = 0;
  /// Interleaved SC16 Q11 receive buffer.
  std::vector<int16_t> buffer;
  /// Stop control.
  rt_stop_event_source stop_control;
};

} // namespace ocudu
