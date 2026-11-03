// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_tx_stream.h"
#include "radio_bladerf_sample_conversion.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include <libbladeRF.h>

using namespace ocudu;

radio_bladerf_tx_stream::radio_bladerf_tx_stream(struct bladerf&           device_,
                                                 const stream_description& description,
                                                 radio_event_notifier&     notifier_) :
  device(device_),
  stream_id(description.stream_id),
  nof_channels(description.nof_channels),
  max_block_size(description.max_block_size),
  timeout(description.timeout),
  notifier(notifier_),
  buffer(2 * description.max_block_size * description.nof_channels)
{
  ocudu_assert(nof_channels > 0, "Invalid number of channels.");
  ocudu_assert(max_block_size > 0, "Invalid block size.");
}

void radio_bladerf_tx_stream::notify(radio_event_type type, std::optional<uint64_t> timestamp)
{
  notifier.on_radio_rt_event({.stream_id  = stream_id,
                              .channel_id = std::nullopt,
                              .source     = radio_event_source::TRANSMIT,
                              .type       = type,
                              .timestamp  = timestamp});
}

void radio_bladerf_tx_stream::transmit(const baseband_gateway_buffer_reader&        data,
                                       const baseband_gateway_transmitter_metadata& tx_md)
{
  ocudu_assert(data.get_nof_channels() == nof_channels,
               "The number of channels (i.e., {}) does not match the stream (i.e., {}).",
               data.get_nof_channels(),
               nof_channels);

  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    return;
  }

  unsigned                   nof_samples = data.get_nof_samples();
  unsigned                   offset      = 0;
  baseband_gateway_timestamp timestamp   = tx_md.ts;

  // Discard the samples that overlap with samples already handed to the device.
  if (in_burst && (timestamp < next_timestamp)) {
    notify(radio_event_type::LATE, timestamp);
    if (timestamp + nof_samples <= next_timestamp) {
      return;
    }
    offset    = next_timestamp - timestamp;
    timestamp = next_timestamp;
  }

  bladerf_metadata md = {};
  md.timestamp        = timestamp;
  if (!in_burst) {
    md.flags = BLADERF_META_FLAG_TX_BURST_START;
    notify(radio_event_type::START_OF_BURST, timestamp);
  } else if (timestamp > next_timestamp) {
    // The library fills the gap with zeros.
    md.flags = BLADERF_META_FLAG_TX_UPDATE_TIMESTAMP;
  }

  while (offset < nof_samples) {
    unsigned block_size = std::min(nof_samples - offset, max_block_size);

    convert_ci16_to_bladerf_q11(buffer, data, offset, block_size);

    int status = bladerf_sync_tx(&device, buffer.data(), block_size * nof_channels, &md, timeout.count());
    if (status != 0) {
      fmt::println("Error: bladeRF transmit failed. {}.", bladerf_strerror(status));
      notify(radio_event_type::OTHER, md.timestamp);
      return;
    }

    in_burst = true;
    offset += block_size;
    md.timestamp += block_size;
    md.flags       = 0;
    next_timestamp = md.timestamp;
  }
}

void radio_bladerf_tx_stream::stop()
{
  stop_control.stop();

  if (!in_burst) {
    return;
  }

  // Closes the burst with a few zero samples, which flushes the pending samples to the device.
  std::fill(buffer.begin(), buffer.end(), 0);
  bladerf_metadata md = {};
  md.timestamp        = next_timestamp;
  md.flags            = BLADERF_META_FLAG_TX_BURST_END;
  int status          = bladerf_sync_tx(&device, buffer.data(), nof_channels * 4, &md, timeout.count());
  if (status != 0) {
    fmt::println("Error: bladeRF failed to end the transmit burst. {}.", bladerf_strerror(status));
  }

  in_burst = false;
  notify(radio_event_type::END_OF_BURST, next_timestamp);
}
