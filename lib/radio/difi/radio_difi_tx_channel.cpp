// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_tx_channel.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>

using namespace ocudu;

radio_difi_tx_channel::radio_difi_tx_channel(const channel_description& config_, ocudulog::basic_logger& logger_) :
  fragment_scratch(config_.pkt_samples),
  config(config_),
  socket(logger_),
  tx_buf(DIFI_DATA_HEADER_SIZE + config_.pkt_samples * DIFI_BYTES_PER_IQ16_SAMPLE)
{
  ocudu_assert((config.pkt_samples > 0) && (config.pkt_samples <= DIFI_MAX_PKT_SAMPLES),
               "Invalid number of samples per DIFI packet, i.e., {}.",
               config.pkt_samples);
}

void radio_difi_tx_channel::transmit(span<const ci16_t> samples,
                                     uint64_t           timestamp,
                                     unsigned           sample_start,
                                     unsigned           sample_end)
{
  if (!socket.is_open()) {
    return;
  }

  const auto nof_samples = static_cast<unsigned>(samples.size());

  // Fragment across consecutive data packets of at most pkt_samples each: a whole slot exceeds both
  // the maximum UDP payload and the receive buffer of typical DIFI implementations.
  for (unsigned offset = 0; offset != nof_samples;) {
    const unsigned nof_chunk = std::min(config.pkt_samples, nof_samples - offset);
    const unsigned chunk_end = offset + nof_chunk;

    // A fully active fragment is packed straight from the caller's buffer. Only a fragment that overlaps
    // silence goes through the fixed scratch array, so no fragment costs an allocation or an extra copy.
    span<const ci16_t> fragment;
    if ((sample_start <= offset) && (chunk_end <= sample_end)) {
      fragment = samples.subspan(offset, nof_chunk);
    } else {
      const span<ci16_t> scratch      = span<ci16_t>(fragment_scratch).first(nof_chunk);
      const unsigned     active_start = std::clamp(sample_start, offset, chunk_end);
      const unsigned     active_end   = std::clamp(sample_end, active_start, chunk_end);
      std::fill(scratch.begin(), scratch.end(), ci16_t(0, 0));
      std::copy(
          samples.begin() + active_start, samples.begin() + active_end, scratch.begin() + (active_start - offset));
      fragment = scratch;
    }
    // Each fragment carries the timestamp of its own first sample.
    const uint64_t chunk_ts = timestamp + offset;

    uint32_t full_secs = 0;
    uint64_t frac_ps   = 0;
    difi_ticks_to_time(static_cast<uint64_t>(static_cast<int64_t>(chunk_ts) + epoch_offset),
                       config.sample_rate_Hz,
                       full_secs,
                       frac_ps);

    // Periodic context re-send: send before the data packet at each interval boundary.
    if (pkts_since_ctx >= CTX_INTERVAL) {
      send_context_packet(full_secs, frac_ps);
      pkts_since_ctx = 0;
    }

    difi_data_packet_params p;
    p.stream_id     = config.difi_stream_id;
    p.full_secs     = full_secs;
    p.frac_ps       = frac_ps;
    p.bit_depth     = config.bit_depth;
    p.pkt_n         = data_pkt_n;
    p.iq_byte_order = config.iq_byte_order;

    const size_t pkt_bytes = difi_data_packet_size(config.bit_depth, nof_chunk);
    ocudu_assert(pkt_bytes <= tx_buf.size(),
                 "Data packet of {} bytes exceeds the fixed packet buffer of {} bytes.",
                 pkt_bytes,
                 tx_buf.size());

    build_difi_data_packet(tx_buf.data(), p, fragment);

    if (!socket.send(tx_buf.data(), pkt_bytes)) {
      // Drop the rest of this buffer. The receiver detects the timestamp gap and zero-fills.
      return;
    }

    data_pkt_n = (data_pkt_n + 1U) & 0xFU;
    ++pkts_since_ctx;
    offset += nof_chunk;
  }
}

void radio_difi_tx_channel::send_context_packet(uint32_t full_secs, uint64_t frac_ps)
{
  last_ctx_full_secs = full_secs;
  last_ctx_frac_ps   = frac_ps;

  difi_context_packet_params p;
  p.stream_id      = config.difi_stream_id;
  p.full_secs      = full_secs;
  p.frac_ps        = frac_ps;
  p.sample_rate_Hz = config.sample_rate_Hz;
  p.center_freq_Hz = config.center_freq_Hz;
  p.bit_depth      = config.bit_depth;
  p.rf_gain_dB     = config.rf_gain_dB;
  p.if_gain_dB     = config.if_gain_dB;
  p.ctx_pkt_n      = ctx_pkt_n;

  uint8_t buf[DIFI_CONTEXT_PACKET_SIZE];
  build_difi_context_packet(buf, p);

  if (!socket.send(buf, DIFI_CONTEXT_PACKET_SIZE)) {
    return;
  }

  ctx_pkt_n = (ctx_pkt_n + 1U) & 0xFU;
}

bool radio_difi_tx_channel::start(baseband_gateway_timestamp init_time, int64_t epoch_offset_ticks)
{
  if (!socket.open_tx(config.ip, config.port)) {
    return false;
  }

  epoch_offset = epoch_offset_ticks;

  uint32_t full_secs = 0;
  uint64_t frac_ps   = 0;
  difi_ticks_to_time(
      static_cast<uint64_t>(static_cast<int64_t>(init_time) + epoch_offset), config.sample_rate_Hz, full_secs, frac_ps);

  send_context_packet(full_secs, frac_ps);
  return true;
}

void radio_difi_tx_channel::set_freq(double center_freq_Hz)
{
  config.center_freq_Hz = center_freq_Hz;
  if (socket.is_open()) {
    send_context_packet(last_ctx_full_secs, last_ctx_frac_ps);
  }
}

void radio_difi_tx_channel::set_gain(double rf_gain_dB, double if_gain_dB)
{
  config.rf_gain_dB = rf_gain_dB;
  config.if_gain_dB = if_gain_dB;
  if (socket.is_open()) {
    send_context_packet(last_ctx_full_secs, last_ctx_frac_ps);
  }
}

void radio_difi_tx_channel::stop()
{
  socket.close();
}
