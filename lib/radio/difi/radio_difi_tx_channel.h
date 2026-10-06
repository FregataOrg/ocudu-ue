// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_difi_context_packet.h"
#include "radio_difi_data_packet.h"
#include "radio_difi_udp_socket.h"
#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/baseband_gateway_timestamp.h"
#include "ocudu/ocudulog/ocudulog.h"
#include <array>
#include <cstdint>
#include <string>

namespace ocudu {

/// \brief Sends the IQ samples of one antenna port as a DIFI stream of data packets over UDP.
///
/// Each channel is a complete DIFI stream of its own: it has its own socket, stream identifier, packet counters and
/// context packets.
class radio_difi_tx_channel
{
public:
  /// Parameters required to create a DIFI transmit channel.
  struct channel_description {
    /// Destination IP address for outgoing DIFI packets.
    std::string ip;
    /// Destination UDP port for outgoing DIFI packets.
    uint16_t port;
    /// DIFI 32-bit stream identifier embedded in every packet header.
    uint32_t difi_stream_id;
    /// IQ sample bit depth: 8 or 16.
    unsigned bit_depth;
    /// Byte order of 16-bit IQ components in transmitted packets.
    difi_iq_byte_order iq_byte_order = difi_iq_byte_order::big;
    /// Sample rate in Hz, used for timestamp conversion (sample ticks <-> seconds).
    double sample_rate_Hz;
    /// RF centre frequency in Hz, encoded in the DIFI context packet rf_ref_freq field.
    double center_freq_Hz;
    /// RF gain in dB, encoded in the lower 16 bits of the context packet gains field.
    double rf_gain_dB;
    /// IF gain in dB, encoded in the upper 16 bits of the context packet gains field.
    double if_gain_dB;
  };

  /// \brief Maximum IQ samples per data packet; larger transmit buffers are fragmented.
  ///
  /// 7708 bytes at 16-bit: inside one datagram and gr-difi's 9000-byte buffer, and divides every slot.
  static constexpr unsigned MAX_PKT_SAMPLES = 1920;

  radio_difi_tx_channel(const channel_description& config_, ocudulog::basic_logger& logger_);

  /// \brief Sends \p samples as data packets, the first one stamped with \p timestamp.
  ///
  /// Samples outside [\p sample_start, \p sample_end) are sent as zeros, since the caller does not guarantee those
  /// regions are zeroed. Does nothing unless the channel is started.
  void transmit(span<const ci16_t> samples, uint64_t timestamp, unsigned sample_start, unsigned sample_end);

  /// \brief Starts the channel and sends its first context packet.
  ///
  /// \p epoch_offset_ticks is added to every timestamp put on the wire, mapping the baseband timeline onto UTC.
  /// \return True if the socket was opened.
  bool start(baseband_gateway_timestamp init_time, int64_t epoch_offset_ticks);

  /// Stops the channel.
  void stop();

  /// Update the RF centre frequency and immediately re-send the context packet.
  void set_freq(double center_freq_Hz);

  /// Update the RF and IF gains and immediately re-send the context packet.
  void set_gain(double rf_gain_dB, double if_gain_dB);

private:
  /// Largest data packet, at the widest sample format (16-bit, 4 bytes per IQ sample).
  static constexpr size_t MAX_PKT_BYTES = DIFI_DATA_HEADER_SIZE + MAX_PKT_SAMPLES * 4;

  /// How often (in data packets) to re-send the context packet.
  static constexpr unsigned CTX_INTERVAL = 100;

  /// Build and send a context packet with the supplied timestamp.
  void send_context_packet(uint32_t full_secs, uint64_t frac_ps);

  /// \brief Holds one fragment whose span is only partly active, with the silent part zero-filled.
  ///
  /// Fragments that are entirely active are packed straight from the caller's buffer, so the transmit
  /// path never copies or allocates a whole buffer.
  std::array<ci16_t, MAX_PKT_SAMPLES> fragment_scratch;

  channel_description   config;
  radio_difi_udp_socket socket;
  /// Context packet sequence counter (mod-16, independent of data packet counter).
  uint8_t ctx_pkt_n = 0;
  /// Data packet sequence counter (mod-16).
  uint8_t data_pkt_n = 0;
  /// Number of data packets sent since the last context packet.
  /// Initialised to 1 so the first transmit() does not immediately re-send the
  /// context packet that start() already sent.
  unsigned pkts_since_ctx = 1;
  /// Packet buffer, sized for the largest data packet so the transmit path never allocates.
  std::array<uint8_t, MAX_PKT_BYTES> tx_buf;
  /// Timestamp of the most recently sent context packet — reused by set_freq/set_gain.
  uint32_t last_ctx_full_secs = 0;
  uint64_t last_ctx_frac_ps   = 0;
  /// Offset added to a local timestamp to express it on the UTC wire timeline.
  int64_t epoch_offset = 0;
};

} // namespace ocudu
