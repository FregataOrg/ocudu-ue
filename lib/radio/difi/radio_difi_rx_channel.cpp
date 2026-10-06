// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_difi_rx_channel.h"
#include <algorithm>
#include <chrono>

using namespace ocudu;

/// Maximum UDP payload size in bytes.
static constexpr size_t MAX_UDP_PAYLOAD = 65507;

/// \brief Span of samples the receive socket buffer holds.
///
/// The socket is the only slack while the lower physical layer is busy, so it is sized in time rather than
/// bytes: 50 ms covers a stall of many slots at any bandwidth, about 98 MB at 491.52 Msps.
static constexpr std::chrono::milliseconds RX_SOCKET_BUFFER_DURATION{50};

/// Largest number of IQ samples one datagram can carry, reached at 8-bit depth (2 bytes per sample).
static constexpr size_t MAX_SAMPLES_PER_DATAGRAM = (MAX_UDP_PAYLOAD - DIFI_DATA_HEADER_SIZE) / 2;

/// DIFI packet type for IF data with stream identifier.
static constexpr uint8_t DIFI_PKT_TYPE_DATA = 0x1U;

static inline uint32_t read_u32_be(const uint8_t* p)
{
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

static inline uint64_t read_u64_be(const uint8_t* p)
{
  return (static_cast<uint64_t>(read_u32_be(p)) << 32) | read_u32_be(p + 4);
}

/// Unpacks \c nof_samples interleaved IQ samples from \c payload into \c dst.
static void unpack_samples(const uint8_t*     payload,
                           unsigned           nof_samples,
                           unsigned           bit_depth,
                           difi_iq_byte_order byte_order,
                           span<ci16_t>       dst)
{
  if (bit_depth == 16) {
    difi_unpack_iq16(
        dst.first(nof_samples), span<const uint8_t>(payload, nof_samples * DIFI_BYTES_PER_IQ16_SAMPLE), byte_order);
    return;
  }

  // 8-bit samples are signed bytes; scale back to int16 by shifting left 8.
  for (unsigned i = 0; i != nof_samples; ++i) {
    const int16_t re = static_cast<int16_t>(static_cast<int8_t>(payload[i * 2 + 0])) << 8;
    const int16_t im = static_cast<int16_t>(static_cast<int8_t>(payload[i * 2 + 1])) << 8;
    dst[i]           = ci16_t(re, im);
  }
}

radio_difi_rx_channel::radio_difi_rx_channel(const channel_description& config_,
                                             radio_event_notifier&      notifier_,
                                             ocudulog::basic_logger&    logger_) :
  config(config_), notifier(notifier_), socket(logger_), rx_buf(MAX_UDP_PAYLOAD)
{
  carry_samples.reserve(MAX_SAMPLES_PER_DATAGRAM);
}

void radio_difi_rx_channel::start()
{
  carry_samples.clear();
  carry_ts = 0;

  const double bytes_per_sample = (config.bit_depth == 8) ? 2.0 : 4.0;
  const double buffer_duration_s =
      std::chrono::duration_cast<std::chrono::duration<double>>(RX_SOCKET_BUFFER_DURATION).count();
  const auto rx_buffer_bytes = static_cast<size_t>(config.sample_rate_Hz * bytes_per_sample * buffer_duration_s);
  socket.open_rx(
      config.ip, config.port, std::max<size_t>(rx_buffer_bytes, radio_difi_udp_socket::RX_SOCKET_BUFFER_BYTES));
}

void radio_difi_rx_channel::stop()
{
  socket.close();
}

unsigned radio_difi_rx_channel::position_block(int64_t local_ts, unsigned nof_block)
{
  const unsigned nof_requested = current_buffer.size();
  const int64_t  delta         = local_ts - static_cast<int64_t>(buffer_ts + nof_filled);

  if (delta < 0) {
    const auto stale = static_cast<uint64_t>(-delta);
    return (stale >= nof_block) ? nof_block : static_cast<unsigned>(stale);
  }

  if (delta > 0) {
    // Datagrams were lost. Zero-fill the missing span so what did arrive stays at its correct position.
    const auto gap = static_cast<unsigned>(std::min<uint64_t>(delta, nof_requested - nof_filled));
    std::fill_n(current_buffer.begin() + nof_filled, gap, ci16_t(0, 0));
    if (!gap_reported) {
      radio_event_notifier::event_description ev;
      ev.stream_id  = config.stream_id;
      ev.channel_id = config.channel_id;
      ev.source     = radio_event_source::RECEIVE;
      ev.type       = radio_event_type::OVERFLOW;
      ev.timestamp  = buffer_ts + nof_filled;
      notifier.on_radio_rt_event(ev);
      gap_reported = true;
    }
    nof_filled += gap;
  }

  return 0;
}

void radio_difi_rx_channel::begin_buffer(span<ci16_t> buffer, uint64_t base_ts)
{
  current_buffer = buffer;
  buffer_ts      = base_ts;
  nof_filled     = 0;
  gap_reported   = false;

  if (carry_samples.empty()) {
    return;
  }

  const unsigned nof_requested = current_buffer.size();
  const auto     nof_carry     = static_cast<unsigned>(carry_samples.size());
  const unsigned skip          = position_block(static_cast<int64_t>(carry_ts), nof_carry);
  if ((skip >= nof_carry) || (nof_filled >= nof_requested)) {
    carry_samples.clear();
    return;
  }

  const unsigned nof_write = std::min(nof_carry - skip, nof_requested - nof_filled);
  std::copy_n(carry_samples.begin() + skip, nof_write, current_buffer.begin() + nof_filled);
  nof_filled += nof_write;
  if (skip + nof_write < nof_carry) {
    carry_samples.erase(carry_samples.begin(), carry_samples.begin() + skip + nof_write);
    carry_ts += skip + nof_write;
  } else {
    carry_samples.clear();
  }
}

radio_difi_rx_channel::read_status radio_difi_rx_channel::try_read(data_packet& packet)
{
  const ssize_t n = socket.try_recv(rx_buf.data(), rx_buf.size());
  if (n == 0) {
    return read_status::empty;
  }
  if (n < 0) {
    return read_status::error;
  }

  const auto     len = static_cast<size_t>(n);
  const uint8_t* buf = rx_buf.data();
  if (len < DIFI_DATA_HEADER_SIZE) {
    return read_status::discarded;
  }

  // Packet type lives in bits[31:28]. Context and unknown types carry no samples.
  const uint32_t header = read_u32_be(buf + 0);
  if (static_cast<uint8_t>((header >> 28) & 0xFU) != DIFI_PKT_TYPE_DATA) {
    return read_status::discarded;
  }

  if (read_u32_be(buf + 4) != config.difi_stream_id) {
    return read_status::discarded;
  }

  const unsigned bytes_per_sample = (config.bit_depth == 8) ? 2U : 4U;

  packet.timestamp   = difi_time_to_ticks(read_u32_be(buf + 16), read_u64_be(buf + 20), config.sample_rate_Hz);
  packet.payload     = buf + DIFI_DATA_HEADER_SIZE;
  packet.nof_samples = static_cast<unsigned>((len - DIFI_DATA_HEADER_SIZE) / bytes_per_sample);
  return read_status::data;
}

void radio_difi_rx_channel::write_packet(const data_packet& packet, int64_t local_ts)
{
  const unsigned nof_requested    = current_buffer.size();
  const unsigned bytes_per_sample = (config.bit_depth == 8) ? 2U : 4U;
  const unsigned nof_pkt          = packet.nof_samples;

  const unsigned skip = position_block(local_ts, nof_pkt);
  if (skip >= nof_pkt) {
    return;
  }
  if (nof_filled == nof_requested) {
    // The gap alone filled the buffer; this packet belongs to the next one.
    const unsigned nof_carry = nof_pkt - skip;
    carry_samples.resize(nof_carry);
    unpack_samples(
        packet.payload + skip * bytes_per_sample, nof_carry, config.bit_depth, config.iq_byte_order, carry_samples);
    carry_ts = static_cast<uint64_t>(local_ts) + skip;
    return;
  }

  const unsigned nof_write = std::min(nof_pkt - skip, nof_requested - nof_filled);
  unpack_samples(packet.payload + skip * bytes_per_sample,
                 nof_write,
                 config.bit_depth,
                 config.iq_byte_order,
                 current_buffer.subspan(nof_filled, nof_write));
  nof_filled += nof_write;

  if (skip + nof_write < nof_pkt) {
    // The packet runs past the end of this buffer. Keep the tail for the next call.
    const unsigned nof_carry = nof_pkt - skip - nof_write;
    carry_samples.resize(nof_carry);
    unpack_samples(packet.payload + (skip + nof_write) * bytes_per_sample,
                   nof_carry,
                   config.bit_depth,
                   config.iq_byte_order,
                   carry_samples);
    carry_ts = static_cast<uint64_t>(local_ts) + skip + nof_write;
  }
}

void radio_difi_rx_channel::end_buffer()
{
  const unsigned nof_requested = current_buffer.size();
  if (nof_filled != nof_requested) {
    std::fill_n(current_buffer.begin() + nof_filled, nof_requested - nof_filled, ci16_t(0, 0));
  }
}
