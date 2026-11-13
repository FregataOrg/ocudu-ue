// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_bladerf_rx_stream.h"
#include "radio_bladerf_tx_stream.h"
#include "ocudu/gateways/baseband/baseband_gateway.h"

namespace ocudu {

/// Baseband gateway that groups a bladeRF transmit stream and a bladeRF receive stream.
class radio_bladerf_baseband_gateway : public baseband_gateway
{
public:
  /// Creates the transmit and receive streams.
  radio_bladerf_baseband_gateway(::bladerf&                                         device,
                                 radio_event_notifier&                              notifier,
                                 const radio_bladerf_tx_stream::stream_description& tx_description,
                                 const radio_bladerf_rx_stream::stream_description& rx_description) :
    tx_buffer_size(tx_description.max_block_size),
    rx_buffer_size(rx_description.max_block_size),
    tx_stream(device, tx_description, notifier),
    rx_stream(device, rx_description, notifier)
  {
  }

  // See interface for documentation.
  unsigned get_transmitter_optimal_buffer_size() const override { return tx_buffer_size; }

  // See interface for documentation.
  unsigned get_receiver_optimal_buffer_size() const override { return rx_buffer_size; }

  // See interface for documentation.
  baseband_gateway_transmitter& get_transmitter() override { return tx_stream; }

  // See interface for documentation.
  baseband_gateway_receiver& get_receiver() override { return rx_stream; }

  /// Gets the transmit stream.
  radio_bladerf_tx_stream& get_tx_stream() { return tx_stream; }

  /// Gets the receive stream.
  radio_bladerf_rx_stream& get_rx_stream() { return rx_stream; }

private:
  /// Transmit buffer size in samples per channel, equal to the synchronous interface buffer size.
  unsigned tx_buffer_size;
  /// Receive buffer size in samples per channel, equal to the synchronous interface buffer size.
  unsigned rx_buffer_size;
  /// Transmit stream.
  radio_bladerf_tx_stream tx_stream;
  /// Receive stream.
  radio_bladerf_rx_stream rx_stream;
};

} // namespace ocudu
