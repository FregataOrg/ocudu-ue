// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_bladerf_rx_stream.h"
#include "radio_bladerf_sample_conversion.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/ocuduvec/zero.h"
#include <libbladeRF.h>

using namespace ocudu;

/// Maximum number of consecutive timed out receive calls before giving up.
static constexpr unsigned MAX_NOF_RX_TIMEOUTS = 10;

radio_bladerf_rx_stream::radio_bladerf_rx_stream(::bladerf&                device_,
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

void radio_bladerf_rx_stream::start(baseband_gateway_timestamp init_time)
{
  pending_start_time = init_time;
  stop_control.reset();
}

void radio_bladerf_rx_stream::stop()
{
  stop_control.stop();
}

void radio_bladerf_rx_stream::notify(radio_event_type type, std::optional<uint64_t> timestamp)
{
  notifier.on_radio_rt_event({.stream_id  = stream_id,
                              .channel_id = std::nullopt,
                              .source     = radio_event_source::RECEIVE,
                              .type       = type,
                              .timestamp  = timestamp});
}

baseband_gateway_receiver::metadata radio_bladerf_rx_stream::on_receive_failure(baseband_gateway_buffer_writer& data)
{
  for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
    ocuduvec::zero(data[i_channel]);
  }

  metadata ret = {.ts = next_timestamp};
  notify(radio_event_type::OTHER, next_timestamp);
  next_timestamp += data.get_nof_samples();
  return ret;
}

baseband_gateway_receiver::metadata radio_bladerf_rx_stream::receive(baseband_gateway_buffer_writer& data)
{
  ocudu_assert(data.get_nof_channels() == nof_channels,
               "The number of channels (i.e., {}) does not match the stream (i.e., {}).",
               data.get_nof_channels(),
               nof_channels);

  metadata ret = {};

  auto token = stop_control.get_token();
  if (OCUDU_UNLIKELY(token.is_stop_requested())) {
    for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
      ocuduvec::zero(data[i_channel]);
    }
    return ret;
  }

  unsigned nof_samples   = data.get_nof_samples();
  unsigned nof_received  = 0;
  unsigned nof_timeouts  = 0;
  bool     overflow_seen = false;

  while (nof_received < nof_samples) {
    // Stop requests interrupt the retries, which can otherwise last several timeouts.
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      for (unsigned i_channel = 0; i_channel != nof_channels; ++i_channel) {
        ocuduvec::zero(data[i_channel]);
      }
      return {};
    }

    unsigned block_size = std::min(nof_samples - nof_received, max_block_size);

    bladerf_metadata md = {};
    md.flags            = BLADERF_META_FLAG_RX_NOW;

    // The first reception after start waits for the start time and discards earlier samples.
    baseband_gateway_timestamp start_time = pending_start_time.load(std::memory_order_relaxed);
    if ((nof_received == 0) && (start_time != 0)) {
      md.flags     = 0;
      md.timestamp = start_time;
    }

    int status = bladerf_sync_rx(&device, buffer.data(), block_size * nof_channels, &md, timeout.count());

    if ((status == BLADERF_ERR_TIME_PAST) && (start_time != 0)) {
      fmt::println("Warning: bladeRF receive start time {} is in the past. Receiving from the current time.",
                   start_time);
      pending_start_time = 0;
      continue;
    }

    if (status == BLADERF_ERR_TIMEOUT) {
      if (++nof_timeouts >= MAX_NOF_RX_TIMEOUTS) {
        fmt::println("Error: exceeded the maximum number of bladeRF receive timeouts.");
        return on_receive_failure(data);
      }
      continue;
    }

    // The library restarts the stream on the next call after a stream error.
    if (status != 0) {
      fmt::println("Error: bladeRF receive failed. {}.", bladerf_strerror(status));
      return on_receive_failure(data);
    }

    pending_start_time = 0;

    // Guards against a call that returns no samples, which would otherwise restart the buffer at a stale timestamp.
    unsigned nof_block_samples = md.actual_count / nof_channels;
    if (nof_block_samples == 0) {
      continue;
    }

    // The library flags an overrun by returning fewer samples than requested. The same status bit also carries the
    // hardware flag that reports an empty transmit FIFO at a scheduled transmission time.
    bool overrun = md.actual_count < block_size * nof_channels;
    if (overrun && !overflow_seen) {
      overflow_seen = true;
      notify(radio_event_type::OVERFLOW, md.timestamp);
    }
    if ((md.status & BLADERF_META_FLAG_RX_HW_UNDERFLOW) && !overrun) {
      notifier.on_radio_rt_event({.stream_id  = stream_id,
                                  .channel_id = std::nullopt,
                                  .source     = radio_event_source::TRANSMIT,
                                  .type       = radio_event_type::UNDERFLOW,
                                  .timestamp  = md.timestamp});
    }

    // Restart the buffer on a discontinuity so that the returned samples are contiguous in time.
    if ((nof_received != 0) && (md.timestamp != ret.ts + nof_received)) {
      if (!overflow_seen) {
        overflow_seen = true;
        notify(radio_event_type::OVERFLOW, md.timestamp);
      }
      nof_received = 0;
    }

    // The library only flags samples dropped within a call, so a gap since the previous reception is checked here.
    bool continues_previous = (nof_received == 0) && (start_time == 0) && (next_timestamp != 0);
    if (continues_previous && (md.timestamp != next_timestamp) && !overflow_seen) {
      overflow_seen = true;
      notify(radio_event_type::OVERFLOW, md.timestamp);
    }

    // In non-immediate mode, the library leaves the requested start timestamp untouched in the metadata.
    if (nof_received == 0) {
      ret.ts = md.timestamp;
    }

    convert_bladerf_q11_to_ci16(data, nof_received, buffer, nof_block_samples);
    nof_received += nof_block_samples;
  }

  next_timestamp = ret.ts + nof_samples;
  return ret;
}
