// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Loopback integration test for radio_difi_tx_stream: binds a UDP socket, drives start() and
/// transmit(), and validates the received bytes, serving the role of a capture without external tools.

#include "radio_difi_context_packet.h"
#include "radio_difi_data_packet.h"
#include "radio_difi_tx_stream.h"
#include "radio_difi_udp_socket.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/radio_event_notifier.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

using namespace ocudu;

/// Logger for sockets built directly by these tests.
static ocudulog::basic_logger& test_socket_logger()
{
  return ocudulog::fetch_basic_logger("difi:test", false);
}

// ---- Stubs ------------------------------------------------------------------

/// No-op event notifier.
class null_notifier : public radio_event_notifier
{
public:
  void on_radio_rt_event(const event_description&) override {}
};

/// Simple in-memory buffer reader backed by a fixed vector of ci16_t samples.
class simple_buffer_reader : public baseband_gateway_buffer_reader
{
public:
  explicit simple_buffer_reader(std::vector<ci16_t> samples_) : samples(std::move(samples_)) {}

  unsigned           get_nof_channels() const override { return 1; }
  unsigned           get_nof_samples() const override { return static_cast<unsigned>(samples.size()); }
  span<const ci16_t> get_channel_buffer(unsigned /*channel_idx*/) const override { return samples; }

private:
  std::vector<ci16_t> samples;
};

// ---- Helpers ----------------------------------------------------------------

static uint32_t read_u32_be(const uint8_t* p)
{
  return (static_cast<uint32_t>(p[0]) << 24) | (static_cast<uint32_t>(p[1]) << 16) |
         (static_cast<uint32_t>(p[2]) << 8) | static_cast<uint32_t>(p[3]);
}

static uint64_t read_u64_be(const uint8_t* p)
{
  return (static_cast<uint64_t>(read_u32_be(p)) << 32) | read_u32_be(p + 4);
}

/// Reads one IQ component from the payload. Like every metadata field, the 16-bit IQ payload is big
/// endian, as VITA-49.2 puts the whole packet in network byte order.
static int16_t read_i16_iq(const uint8_t* p)
{
  return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | static_cast<uint16_t>(p[1]));
}

// ---- Test fixture -----------------------------------------------------------

/// Creates a tx stream sending to 127.0.0.1:14991 and a matching Rx socket.
/// Port 14991 is chosen to avoid conflicts with any live DIFI traffic.
class TxStreamLoopback : public ::testing::Test
{
protected:
  static constexpr uint16_t TEST_PORT   = 14991;
  static constexpr uint32_t STREAM_ID   = 0x00000001U;
  static constexpr double   SAMPLE_RATE = 1920000.0;

  void SetUp() override
  {
    ASSERT_TRUE(rx_sock.open_rx("127.0.0.1", TEST_PORT)) << "Failed to open Rx socket";
    ASSERT_NO_FATAL_FAILURE(create_tx(difi_iq_byte_order::big));
  }

  /// Creates the transmit stream with the given IQ byte order, replacing any previous one.
  void create_tx(difi_iq_byte_order order)
  {
    radio_difi_tx_stream::stream_description desc;
    desc.ip             = "127.0.0.1";
    desc.channels       = {{TEST_PORT, STREAM_ID}};
    desc.stream_id      = STREAM_ID;
    desc.bit_depth      = 16;
    desc.iq_byte_order  = order;
    desc.sample_rate_Hz = SAMPLE_RATE;
    desc.center_freq_Hz = 3.5e9;
    desc.stream_id_str  = "test:tx:0";

    tx = std::make_unique<radio_difi_tx_stream>(desc, notifier);
    ASSERT_TRUE(tx->is_successful());
  }

  void TearDown() override
  {
    if (tx) {
      tx->stop();
    }
    rx_sock.close();
  }

  /// Receive one packet into \p buf. Returns number of bytes received, or 0 on timeout.
  ssize_t recv_packet(std::vector<uint8_t>& buf)
  {
    buf.resize(65536);
    const ssize_t n = rx_sock.recv(buf.data(), buf.size());
    if (n > 0) {
      buf.resize(static_cast<size_t>(n));
    }
    return n;
  }

  null_notifier                         notifier;
  radio_difi_udp_socket                 rx_sock{test_socket_logger()};
  std::unique_ptr<radio_difi_tx_stream> tx;
};

// ---- Tests ------------------------------------------------------------------

TEST_F(TxStreamLoopback, StartSendsContextPacket)
{
  tx->start(0);

  std::vector<uint8_t> pkt;
  const ssize_t        n = recv_packet(pkt);

  ASSERT_GT(n, 0) << "No packet received — context packet was not sent";
  ASSERT_EQ(pkt.size(), DIFI_CONTEXT_PACKET_SIZE) << "Wrong context packet size";

  // Header: type=0x4 static bits, pkt_n=0, size=27 words.
  const uint32_t header   = read_u32_be(pkt.data());
  const uint32_t expected = 0x49600000U | (0U << 16) | 27U;
  EXPECT_EQ(header, expected) << "Context packet header word mismatch";

  // Stream ID.
  EXPECT_EQ(read_u32_be(pkt.data() + 4), STREAM_ID);

  // State-and-event field at offset 96.
  EXPECT_EQ(read_u32_be(pkt.data() + 96), 0x9FF00000U);

  // Payload format for 16-bit at offset 100.
  EXPECT_EQ(read_u64_be(pkt.data() + 100), 0xa00007cf00000000ULL);
}

TEST_F(TxStreamLoopback, StartContextPacketEncodesRfFreqAndSampleRate)
{
  tx->start(0);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);
  ASSERT_EQ(pkt.size(), DIFI_CONTEXT_PACKET_SIZE);

  // RF reference frequency at offset 52 (3.5 GHz × 2^20).
  const int64_t rf_expected = static_cast<int64_t>(3.5e9 * (1 << 20));
  const int64_t rf_actual   = static_cast<int64_t>(read_u64_be(pkt.data() + 52));
  EXPECT_EQ(rf_actual, rf_expected);

  // Sample rate at offset 76 (1920000 × 2^20).
  const uint64_t sr_expected = static_cast<uint64_t>(SAMPLE_RATE * (1 << 20));
  EXPECT_EQ(read_u64_be(pkt.data() + 76), sr_expected);
}

// DIFI timestamps are absolute UTC, so the session hands both streams an offset that shifts the
// baseband timeline - which starts near zero - onto the wall clock. Transmit must apply it to every
// timestamp it puts on the wire, or a peer reads our stream as originating in 1970.
TEST_F(TxStreamLoopback, EpochOffsetShiftsWireTimestamps)
{
  // One hour of ticks: large enough to be unambiguous, small enough to stay exact.
  const int64_t offset_ticks = static_cast<int64_t>(SAMPLE_RATE) * 3600;

  tx->start(0, offset_ticks);

  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);
  EXPECT_EQ(read_u32_be(ctx.data() + 16), 3600U) << "Context packet must carry the shifted epoch";

  const std::vector<ci16_t>             samples = {ci16_t(1, 2)};
  simple_buffer_reader                  buf(samples);
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = false;
  meta.ts       = 0;
  tx->transmit(buf, meta);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);
  EXPECT_EQ(read_u32_be(pkt.data() + 16), 3600U) << "Data packet must carry the shifted epoch";
}

TEST_F(TxStreamLoopback, TransmitSendsDataPacket)
{
  tx->start(0);
  // Drain the context packet.
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  // Transmit two known samples.
  const std::vector<ci16_t> samples = {ci16_t(0x1000, 0x2000), ci16_t(0x3000, static_cast<int16_t>(0x4000))};
  simple_buffer_reader      buf(samples);
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = false;
  meta.ts       = 0;

  tx->transmit(buf, meta);

  std::vector<uint8_t> pkt;
  const ssize_t        n = recv_packet(pkt);
  ASSERT_GT(n, 0) << "No data packet received";

  // Expected total: 28-byte header + 2 samples × 4 bytes = 36 bytes = 9 words.
  ASSERT_EQ(pkt.size(), 36U);

  // Header: DATA_STATIC_BITS | pkt_n=0 | 9 words.
  const uint32_t header = read_u32_be(pkt.data());
  EXPECT_EQ(header, 0x18600000U | (0U << 16) | 9U);

  // Stream ID.
  EXPECT_EQ(read_u32_be(pkt.data() + 4), STREAM_ID);

  // Class ID: DIFI OUI in upper word, device class 0 in lower word.
  EXPECT_EQ(read_u32_be(pkt.data() + 8), 0x006a621eU);
  EXPECT_EQ(read_u32_be(pkt.data() + 12), 0U);

  // Timestamp (ts=0 → full_secs=0, frac_ps=0).
  EXPECT_EQ(read_u32_be(pkt.data() + 16), 0U);
  EXPECT_EQ(read_u64_be(pkt.data() + 20), 0ULL);

  // IQ payload: int16 pairs in the default big-endian byte order.
  EXPECT_EQ(read_i16_iq(pkt.data() + 28), 0x1000);
  EXPECT_EQ(read_i16_iq(pkt.data() + 30), 0x2000);
  EXPECT_EQ(read_i16_iq(pkt.data() + 32), 0x3000);
  EXPECT_EQ(read_i16_iq(pkt.data() + 34), static_cast<int16_t>(0x4000));
}

// With little-endian byte order the payload carries each component least significant byte first, while the header
// stays big endian.
TEST_F(TxStreamLoopback, TransmitLittleEndianPayload)
{
  ASSERT_NO_FATAL_FAILURE(create_tx(difi_iq_byte_order::little));
  tx->start(0);
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  const std::vector<ci16_t>             samples = {ci16_t(0x1234, static_cast<int16_t>(0xabcd))};
  simple_buffer_reader                  buf(samples);
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = false;
  meta.ts       = 0;
  tx->transmit(buf, meta);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0) << "No data packet received";
  ASSERT_EQ(pkt.size(), 32U);
  EXPECT_EQ(read_u32_be(pkt.data() + 4), STREAM_ID);

  const std::vector<uint8_t> payload(pkt.begin() + 28, pkt.end());
  EXPECT_EQ(payload, (std::vector<uint8_t>{0x34, 0x12, 0xcd, 0xab}));
}

// An empty buffer must still go out, as silence: DIFI is a continuous stream, so omitting one leaves a
// hole, and a receiver that concatenates rather than placing by timestamp then runs slow.
TEST_F(TxStreamLoopback, TransmitEmptyIsSentAsSilence)
{
  tx->start(0);
  // Drain the context packet.
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  simple_buffer_reader                  buf({ci16_t(1, 2), ci16_t(3, 4)});
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = true;
  meta.ts       = 0;

  tx->transmit(buf, meta);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0) << "An empty buffer must still occupy its span of the stream";

  // Both samples present, and both zero: the buffer's own contents are not transmitted when the
  // caller has declared it empty.
  ASSERT_EQ(pkt.size(), 28U + 2U * 4U);
  for (unsigned i = 0; i != 4; ++i) {
    EXPECT_EQ(read_i16_iq(pkt.data() + 28 + i * 2), 0) << "Empty buffer must be sent as zeros, index " << i;
  }
}

// The active range says which samples carry signal, not which are transmitted: the whole buffer goes
// out with the rest zeroed. Sending only the active span would shorten the stream and, since a fragment
// timestamp derives from the buffer start, stamp it one tx_start too early.
TEST_F(TxStreamLoopback, InactiveSamplesAreTransmittedAsZeros)
{
  tx->start(0);
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  // Buffer has 4 samples but only samples [1, 3) carry signal. The inactive entries are deliberately
  // non-zero, so the test distinguishes zero-filling from passing the buffer through untouched.
  const std::vector<ci16_t> samples = {
      ci16_t(0x0100, 0x0200), ci16_t(0x0A00, 0x0B00), ci16_t(0x0C00, 0x0D00), ci16_t(0x0300, 0x0400)};
  simple_buffer_reader                  buf(samples);
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = false;
  meta.ts       = 0;
  meta.tx_start = 1;
  meta.tx_end   = 3;

  tx->transmit(buf, meta);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);

  // All 4 samples -> 44 bytes total.
  ASSERT_EQ(pkt.size(), 28U + 4U * 4U);
  EXPECT_EQ(read_i16_iq(pkt.data() + 28), 0) << "Sample before tx_start must be zeroed";
  EXPECT_EQ(read_i16_iq(pkt.data() + 30), 0) << "Sample before tx_start must be zeroed";
  EXPECT_EQ(read_i16_iq(pkt.data() + 32), 0x0A00);
  EXPECT_EQ(read_i16_iq(pkt.data() + 34), 0x0B00);
  EXPECT_EQ(read_i16_iq(pkt.data() + 36), 0x0C00);
  EXPECT_EQ(read_i16_iq(pkt.data() + 38), 0x0D00);
  EXPECT_EQ(read_i16_iq(pkt.data() + 40), 0) << "Sample at or after tx_end must be zeroed";
  EXPECT_EQ(read_i16_iq(pkt.data() + 42), 0) << "Sample at or after tx_end must be zeroed";
}

// ---- Fragmentation ----------------------------------------------------------
//
// A slot exceeds the maximum UDP payload, so transmit() splits it into MAX_PKT_SAMPLES packets: six.

class TxFragmentation : public ::testing::Test
{
protected:
  static constexpr double   SRATE     = 11520000.0;
  static constexpr unsigned SLOT_LEN  = 11520;
  static constexpr uint32_t STREAM_ID = 0x0000000AU;

  /// Opens an Rx socket on \p port, creates a matching tx stream and drains the context packet.
  void open(uint16_t port, unsigned pkt_samples = DIFI_DEFAULT_PKT_SAMPLES)
  {
    ASSERT_TRUE(rx_sock.open_rx("127.0.0.1", port)) << "Failed to open Rx socket";

    radio_difi_tx_stream::stream_description desc;
    desc.ip             = "127.0.0.1";
    desc.channels       = {{port, STREAM_ID}};
    desc.stream_id      = STREAM_ID;
    desc.bit_depth      = 16;
    desc.sample_rate_Hz = SRATE;
    desc.center_freq_Hz = 1.8425e9;
    desc.stream_id_str  = "test:frag:tx";
    desc.pkt_samples    = pkt_samples;

    tx = std::make_unique<radio_difi_tx_stream>(desc, notifier);
    ASSERT_TRUE(tx->is_successful());

    tx->start(0);
    std::vector<uint8_t> ctx;
    ASSERT_GT(recv_packet(ctx), 0) << "Context packet from start() not received";
  }

  void TearDown() override
  {
    if (tx) {
      tx->stop();
    }
    rx_sock.close();
  }

  ssize_t recv_packet(std::vector<uint8_t>& buf)
  {
    buf.resize(65536);
    const ssize_t n = rx_sock.recv(buf.data(), buf.size());
    if (n > 0) {
      buf.resize(static_cast<size_t>(n));
    }
    return n;
  }

  /// Transmits a ramp of \p nof_samples where sample k is (k, -k), starting at tick \p ts.
  /// The ramp makes payload continuity across fragment boundaries directly checkable.
  void transmit_ramp(unsigned nof_samples, uint64_t ts)
  {
    std::vector<ci16_t> samples(nof_samples);
    for (unsigned k = 0; k != nof_samples; ++k) {
      samples[k] = ci16_t(static_cast<int16_t>(k), static_cast<int16_t>(-static_cast<int>(k)));
    }
    simple_buffer_reader                  buf(samples);
    baseband_gateway_transmitter_metadata meta{};
    meta.is_empty = false;
    meta.ts       = ts;
    tx->transmit(buf, meta);
  }

  /// Total datagram size for a fragment of \p nof_samples at 16-bit depth.
  static size_t pkt_size(unsigned nof_samples) { return DIFI_DATA_HEADER_SIZE + nof_samples * 4UL; }

  null_notifier                         notifier;
  radio_difi_udp_socket                 rx_sock{test_socket_logger()};
  std::unique_ptr<radio_difi_tx_stream> tx;
};

TEST_F(TxFragmentation, SlotSplitsIntoWholePackets)
{
  ASSERT_NO_FATAL_FAILURE(open(15007));

  const unsigned nof_frags = SLOT_LEN / DIFI_DEFAULT_PKT_SAMPLES;
  ASSERT_EQ(nof_frags, 6U) << "A 11520-sample slot must split into exactly 6 fragments of 1920";

  transmit_ramp(SLOT_LEN, 0);

  // Exact fragment timestamps: floor(i * 1920 * 1e12 / 11520000) picoseconds. Fragment 3 falls
  // on 0.5 ms exactly; the rest are recurring fractions truncated towards zero.
  const uint64_t expected_frac_ps[6] = {0, 166666666, 333333333, 500000000, 666666666, 833333333};

  for (unsigned i = 0; i != nof_frags; ++i) {
    std::vector<uint8_t> pkt;
    ASSERT_GT(recv_packet(pkt), 0) << "Fragment " << i << " was not sent";
    ASSERT_EQ(pkt.size(), pkt_size(DIFI_DEFAULT_PKT_SAMPLES)) << "Size of fragment " << i;

    // Header carries the mod-16 packet counter and the total length in 32-bit words.
    const auto     words  = static_cast<uint32_t>(pkt.size() / 4U);
    const uint32_t header = read_u32_be(pkt.data());
    EXPECT_EQ(header, 0x18600000U | (i << 16) | words) << "Header word of fragment " << i;

    EXPECT_EQ(read_u32_be(pkt.data() + 4), STREAM_ID) << "Stream ID of fragment " << i;

    // Every fragment is stamped with the tick of its own first sample.
    EXPECT_EQ(read_u32_be(pkt.data() + 16), 0U) << "full_secs of fragment " << i;
    EXPECT_EQ(read_u64_be(pkt.data() + 20), expected_frac_ps[i]) << "frac_ps of fragment " << i;

    // Payload is contiguous: fragment i must begin at ramp sample i * 1920.
    const auto first = static_cast<int16_t>(i * DIFI_DEFAULT_PKT_SAMPLES);
    EXPECT_EQ(read_i16_iq(pkt.data() + 28), first) << "First I sample of fragment " << i;
    EXPECT_EQ(read_i16_iq(pkt.data() + 30), static_cast<int16_t>(-first)) << "First Q of fragment " << i;
  }

  std::vector<uint8_t> extra;
  EXPECT_EQ(recv_packet(extra), 0) << "Unexpected packet beyond the six fragments";
}

TEST_F(TxFragmentation, ShortFinalFragment)
{
  ASSERT_NO_FATAL_FAILURE(open(15008));

  // One full fragment plus a remainder that must go out as a shorter packet.
  constexpr unsigned TAIL = 500;
  transmit_ramp(DIFI_DEFAULT_PKT_SAMPLES + TAIL, 0);

  std::vector<uint8_t> first;
  ASSERT_GT(recv_packet(first), 0) << "First fragment was not sent";
  EXPECT_EQ(first.size(), pkt_size(DIFI_DEFAULT_PKT_SAMPLES));

  std::vector<uint8_t> tail;
  ASSERT_GT(recv_packet(tail), 0) << "Short final fragment was not sent";
  EXPECT_EQ(tail.size(), pkt_size(TAIL)) << "Final fragment must carry only the remaining samples";

  // Stamped one full fragment later, and the next packet number in sequence.
  EXPECT_EQ(read_u64_be(tail.data() + 20), 166666666ULL);
  EXPECT_EQ((read_u32_be(tail.data()) >> 16) & 0xFU, 1U);

  // Its payload resumes exactly where the first fragment ended.
  EXPECT_EQ(read_i16_iq(tail.data() + 28), static_cast<int16_t>(DIFI_DEFAULT_PKT_SAMPLES));

  std::vector<uint8_t> extra;
  EXPECT_EQ(recv_packet(extra), 0) << "Unexpected third packet";
}

// A configured packet size replaces the default: here the slot goes out as three packets of 3840.
TEST_F(TxFragmentation, ConfiguredPacketSize)
{
  static constexpr unsigned PKT_SAMPLES = 3840;
  ASSERT_NO_FATAL_FAILURE(open(15016, PKT_SAMPLES));

  transmit_ramp(SLOT_LEN, 0);

  for (unsigned i = 0, nof_frags = SLOT_LEN / PKT_SAMPLES; i != nof_frags; ++i) {
    std::vector<uint8_t> pkt;
    ASSERT_GT(recv_packet(pkt), 0) << "Fragment " << i << " was not sent";
    ASSERT_EQ(pkt.size(), pkt_size(PKT_SAMPLES)) << "Size of fragment " << i;
    const auto first = static_cast<int16_t>(i * PKT_SAMPLES);
    EXPECT_EQ(read_i16_iq(pkt.data() + 28), first) << "First I sample of fragment " << i;
  }

  std::vector<uint8_t> extra;
  EXPECT_EQ(recv_packet(extra), 0) << "Unexpected packet beyond the three fragments";
}

TEST_F(TxFragmentation, ExactlyOnePacketIsNotFragmented)
{
  ASSERT_NO_FATAL_FAILURE(open(15009));

  transmit_ramp(DIFI_DEFAULT_PKT_SAMPLES, 0);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);
  EXPECT_EQ(pkt.size(), pkt_size(DIFI_DEFAULT_PKT_SAMPLES));

  std::vector<uint8_t> extra;
  EXPECT_EQ(recv_packet(extra), 0) << "A buffer of exactly the packet size must produce one packet";
}

// ---- PCAP writer ------------------------------------------------------------
//
// Minimal libpcap writer. IPv4 and UDP headers let Wireshark dissect the packets; LINKTYPE_RAW (101).

class pcap_writer
{
public:
  /// Open \p path for writing and emit the global pcap header.
  /// Returns false if the file cannot be opened.
  bool open(const std::string& path)
  {
    file = std::fopen(path.c_str(), "wb");
    if (!file) {
      return false;
    }
    // Global header — all fields written in host byte order; the magic number
    // tells Wireshark which endianness to use when reading.
    write_u32(0xa1b2c3d4); // magic
    write_u16(2);          // version major
    write_u16(4);          // version minor
    write_u32(0);          // UTC offset
    write_u32(0);          // timestamp accuracy
    write_u32(65535);      // snap length
    write_u32(101);        // LINKTYPE_RAW (IPv4)
    return true;
  }

  /// Wrap \p payload in an IPv4/UDP frame and append it to the pcap.
  /// \p pkt_index is used to space timestamps 1 ms apart for readability.
  void write_udp_packet(uint16_t       src_port,
                        uint16_t       dst_port,
                        const uint8_t* payload,
                        size_t         payload_len,
                        unsigned       pkt_index = 0,
                        uint32_t       src_ip    = 0x7f000001U,
                        uint32_t       dst_ip    = 0x7f000001U)
  {
    const auto udp_len      = static_cast<uint16_t>(8U + payload_len);
    const auto ip_total_len = static_cast<uint16_t>(20U + udp_len);

    uint8_t frame[20 + 8 + 65507];

    // ---- IPv4 header (20 bytes) ----
    frame[0]  = 0x45; // version=4, IHL=5
    frame[1]  = 0;    // DSCP/ECN
    frame[2]  = static_cast<uint8_t>(ip_total_len >> 8);
    frame[3]  = static_cast<uint8_t>(ip_total_len);
    frame[4]  = static_cast<uint8_t>(++ip_id_ >> 8);
    frame[5]  = static_cast<uint8_t>(ip_id_);
    frame[6]  = 0x40; // don't fragment
    frame[7]  = 0;    // fragment offset
    frame[8]  = 64;   // TTL
    frame[9]  = 17;   // protocol: UDP
    frame[10] = 0;    // checksum (computed below)
    frame[11] = 0;
    frame[12] = static_cast<uint8_t>(src_ip >> 24);
    frame[13] = static_cast<uint8_t>(src_ip >> 16);
    frame[14] = static_cast<uint8_t>(src_ip >> 8);
    frame[15] = static_cast<uint8_t>(src_ip);
    frame[16] = static_cast<uint8_t>(dst_ip >> 24);
    frame[17] = static_cast<uint8_t>(dst_ip >> 16);
    frame[18] = static_cast<uint8_t>(dst_ip >> 8);
    frame[19] = static_cast<uint8_t>(dst_ip);

    // Compute IPv4 header checksum (one's complement of 16-bit word sum).
    uint32_t sum = 0;
    for (int i = 0; i < 20; i += 2) {
      sum += (static_cast<uint32_t>(frame[i]) << 8) | frame[i + 1];
    }
    while (sum >> 16) {
      sum = (sum & 0xffffU) + (sum >> 16);
    }
    const auto cksum = static_cast<uint16_t>(~sum);
    frame[10]        = static_cast<uint8_t>(cksum >> 8);
    frame[11]        = static_cast<uint8_t>(cksum);

    // ---- UDP header (8 bytes) ----
    frame[20] = static_cast<uint8_t>(src_port >> 8);
    frame[21] = static_cast<uint8_t>(src_port);
    frame[22] = static_cast<uint8_t>(dst_port >> 8);
    frame[23] = static_cast<uint8_t>(dst_port);
    frame[24] = static_cast<uint8_t>(udp_len >> 8);
    frame[25] = static_cast<uint8_t>(udp_len);
    frame[26] = 0; // checksum — optional for IPv4, set to 0
    frame[27] = 0;

    // ---- Payload ----
    std::memcpy(frame + 28, payload, payload_len);

    const size_t total = 28 + payload_len;

    // ---- pcap per-packet header ----
    const auto ts_sec  = static_cast<uint32_t>(std::time(nullptr));
    const auto ts_usec = static_cast<uint32_t>(pkt_index * 1000U); // 1 ms apart
    write_u32(ts_sec);
    write_u32(ts_usec);
    write_u32(static_cast<uint32_t>(total));
    write_u32(static_cast<uint32_t>(total));

    std::fwrite(frame, 1, total, file);
  }

  void close()
  {
    if (file) {
      std::fflush(file);
      std::fclose(file);
      file = nullptr;
    }
  }

  ~pcap_writer() { close(); }

private:
  void write_u16(uint16_t v) { std::fwrite(&v, 2, 1, file); }
  void write_u32(uint32_t v) { std::fwrite(&v, 4, 1, file); }

  FILE*    file   = nullptr;
  uint16_t ip_id_ = 0;
};

// ---- Pcap capture test ------------------------------------------------------

TEST_F(TxStreamLoopback, SetFreqSendsUpdatedContextPacket)
{
  tx->start(0);
  // Drain the startup context packet.
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  // Change frequency and expect a new context packet.
  const double new_freq_Hz = 2.6e9;
  tx->set_freq(new_freq_Hz);

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);
  ASSERT_EQ(pkt.size(), DIFI_CONTEXT_PACKET_SIZE);

  // rf_ref_freq at offset 52 should reflect the new frequency.
  const int64_t expected = static_cast<int64_t>(new_freq_Hz * (1 << 20));
  EXPECT_EQ(static_cast<int64_t>(read_u64_be(pkt.data() + 52)), expected);
}

TEST_F(TxStreamLoopback, SetGainSendsUpdatedContextPacket)
{
  tx->start(0);
  std::vector<uint8_t> ctx;
  ASSERT_GT(recv_packet(ctx), 0);

  // Set RF gain to 6 dB, IF gain to 3 dB.
  ASSERT_TRUE(tx->set_gain(0, 6.0, 3.0));

  std::vector<uint8_t> pkt;
  ASSERT_GT(recv_packet(pkt), 0);
  ASSERT_EQ(pkt.size(), DIFI_CONTEXT_PACKET_SIZE);

  // Gains field at offset 72: upper 16 = if_gain*128, lower 16 = rf_gain*128.
  const uint32_t gains     = read_u32_be(pkt.data() + 72);
  const int16_t  rf_actual = static_cast<int16_t>(gains & 0xFFFFU);
  const int16_t  if_actual = static_cast<int16_t>(gains >> 16);
  EXPECT_EQ(rf_actual, static_cast<int16_t>(6.0 * 128));
  EXPECT_EQ(if_actual, static_cast<int16_t>(3.0 * 128));
}

TEST_F(TxStreamLoopback, WritePcapFile)
{
  static constexpr const char* PCAP_PATH = "/tmp/difi_loopback.pcap";
  static constexpr uint16_t    SRC_PORT  = 12345;
  static constexpr uint16_t    DIFI_PORT = 14991;

  pcap_writer writer;
  ASSERT_TRUE(writer.open(PCAP_PATH)) << "Could not open " << PCAP_PATH << " for writing";

  unsigned pkt_index = 0;

  // ---- Context packet (sent by start()) ----
  tx->start(0);

  std::vector<uint8_t> ctx_pkt;
  ASSERT_GT(recv_packet(ctx_pkt), 0) << "Context packet not received";
  writer.write_udp_packet(SRC_PORT, DIFI_PORT, ctx_pkt.data(), ctx_pkt.size(), pkt_index++);

  // ---- Data packets with varied IQ samples ----
  // 8 samples covering positive, negative, and boundary values.
  const std::vector<ci16_t> samples = {
      ci16_t(0x0100, 0x0200),
      ci16_t(0x0300, 0x0400),
      ci16_t(0x0500, 0x0600),
      ci16_t(0x0700, static_cast<int16_t>(0x0800)),
      ci16_t(static_cast<int16_t>(-0x0100), static_cast<int16_t>(-0x0200)),
      ci16_t(static_cast<int16_t>(-0x0300), static_cast<int16_t>(-0x0400)),
      ci16_t(0x7f00, static_cast<int16_t>(0x8000)),
      ci16_t(0, 0),
  };

  for (int i = 0; i < 3; ++i) {
    simple_buffer_reader                  buf(samples);
    baseband_gateway_transmitter_metadata meta{};
    meta.is_empty = false;
    meta.ts = static_cast<baseband_gateway_timestamp>(i) * static_cast<baseband_gateway_timestamp>(samples.size());

    tx->transmit(buf, meta);

    std::vector<uint8_t> data_pkt;
    ASSERT_GT(recv_packet(data_pkt), 0) << "Data packet " << i << " not received";
    writer.write_udp_packet(SRC_PORT, DIFI_PORT, data_pkt.data(), data_pkt.size(), pkt_index++);
  }

  writer.close();
  std::printf("\n[WritePcapFile] PCAP written to: %s\n"
              "               Open with: wireshark %s\n",
              PCAP_PATH,
              PCAP_PATH);
}

// ---- Event notification tests -----------------------------------------------

/// Notifier that records every event it receives.
class capturing_notifier : public radio_event_notifier
{
public:
  void on_radio_rt_event(const event_description& ev) override { events.push_back(ev); }

  std::vector<event_description> events;
};

/// Underflow: when transmit() is called with a timestamp gap, an UNDERFLOW event
/// must be fired before the packet is sent.
TEST(TxStreamEvents, UnderflowFiredOnTimestampGap)
{
  static constexpr uint16_t PORT      = 15006;
  static constexpr uint32_t STREAM    = 0x00000009U;
  static constexpr double   SRATE     = 1920000.0;
  static constexpr unsigned N_SAMPLES = 4;

  // Rx socket to drain outgoing packets so the socket send() doesn't block.
  radio_difi_udp_socket drain_sock(test_socket_logger());
  ASSERT_TRUE(drain_sock.open_rx("127.0.0.1", PORT));

  capturing_notifier notifier;

  radio_difi_tx_stream::stream_description tx_desc;
  tx_desc.ip             = "127.0.0.1";
  tx_desc.channels       = {{PORT, STREAM}};
  tx_desc.stream_id      = STREAM;
  tx_desc.bit_depth      = 16;
  tx_desc.sample_rate_Hz = SRATE;
  tx_desc.center_freq_Hz = 0.0;
  tx_desc.stream_id_str  = "test:underflow:tx";
  radio_difi_tx_stream tx_stream(tx_desc, notifier);
  tx_stream.start(0); // last_tx_end_ts = 0

  // Drain context packet sent by start().
  std::vector<uint8_t> ctx(65536);
  drain_sock.recv(ctx.data(), ctx.size());

  // First transmit: ts=0, N_SAMPLES samples → last_tx_end_ts = N_SAMPLES.
  // ts (0) == last_tx_end_ts (0) → no underflow.
  const std::vector<ci16_t>             s1(N_SAMPLES, ci16_t(1, 2));
  simple_buffer_reader                  buf1(s1);
  baseband_gateway_transmitter_metadata meta1{};
  meta1.is_empty = false;
  meta1.ts       = 0;
  tx_stream.transmit(buf1, meta1);
  drain_sock.recv(ctx.data(), ctx.size());
  EXPECT_TRUE(notifier.events.empty()) << "No underflow expected for first contiguous packet";

  // Second transmit: ts = N_SAMPLES + 10 (gap of 10) → underflow must fire.
  const std::vector<ci16_t>             s2(N_SAMPLES, ci16_t(3, 4));
  simple_buffer_reader                  buf2(s2);
  baseband_gateway_transmitter_metadata meta2{};
  meta2.is_empty = false;
  meta2.ts       = static_cast<baseband_gateway_timestamp>(N_SAMPLES + 10);
  tx_stream.transmit(buf2, meta2);

  ASSERT_EQ(notifier.events.size(), 1U) << "Expected exactly one UNDERFLOW event";
  EXPECT_EQ(notifier.events[0].type, radio_event_type::UNDERFLOW);
  EXPECT_EQ(notifier.events[0].source, radio_event_source::TRANSMIT);
  EXPECT_EQ(notifier.events[0].stream_id, static_cast<unsigned>(STREAM));

  tx_stream.stop();
  drain_sock.close();
}

// ---- Multiple channels ------------------------------------------------------
//
// Each channel of a buffer is a DIFI stream of its own, on its own port and with its own stream identifier, while
// every channel carries the same timestamps.

/// In-memory buffer reader holding one vector of samples per channel.
class multi_channel_buffer_reader : public baseband_gateway_buffer_reader
{
public:
  explicit multi_channel_buffer_reader(std::vector<std::vector<ci16_t>> channels_) : channels(std::move(channels_)) {}

  unsigned           get_nof_channels() const override { return channels.size(); }
  unsigned           get_nof_samples() const override { return channels.front().size(); }
  span<const ci16_t> get_channel_buffer(unsigned channel_idx) const override { return channels[channel_idx]; }

private:
  std::vector<std::vector<ci16_t>> channels;
};

TEST(TxStreamMultiChannel, EachChannelIsItsOwnDifiStream)
{
  static constexpr unsigned                           NOF_CHANNELS    = 2;
  static constexpr std::array<uint16_t, NOF_CHANNELS> PORTS           = {15040, 15041};
  static constexpr std::array<uint32_t, NOF_CHANNELS> DIFI_STREAM_IDS = {4, 5};
  static constexpr std::array<double, NOF_CHANNELS>   RF_GAINS_dB     = {10.0, 20.0};
  static constexpr double                             NEW_RF_GAIN_dB  = 30.0;
  static constexpr double                             SRATE           = 1920000.0;
  static constexpr unsigned                           NOF_SAMPLES     = 8;
  // Offsets of the fields checked below, in bytes from the start of a packet.
  static constexpr size_t STREAM_ID_OFFSET = 4;
  static constexpr size_t TIMESTAMP_OFFSET = 16;
  static constexpr size_t TIMESTAMP_SIZE   = 12;
  static constexpr size_t GAINS_OFFSET     = 72;
  // Context packet gains are in units of 1/128 dB.
  static constexpr double GAIN_SCALE = 128.0;

  std::array<std::unique_ptr<radio_difi_udp_socket>, NOF_CHANNELS> rx_socks;
  for (unsigned channel_id = 0; channel_id != NOF_CHANNELS; ++channel_id) {
    rx_socks[channel_id] = std::make_unique<radio_difi_udp_socket>(test_socket_logger());
    ASSERT_TRUE(rx_socks[channel_id]->open_rx("127.0.0.1", PORTS[channel_id]));
  }

  auto recv_packet = [&rx_socks](unsigned channel_id) {
    std::vector<uint8_t> buf(65536);
    const ssize_t        n = rx_socks[channel_id]->recv(buf.data(), buf.size());
    buf.resize(std::max<ssize_t>(n, 0));
    return buf;
  };

  null_notifier                            notifier;
  radio_difi_tx_stream::stream_description desc;
  desc.ip = "127.0.0.1";
  for (unsigned channel_id = 0; channel_id != NOF_CHANNELS; ++channel_id) {
    desc.channels.push_back({PORTS[channel_id], DIFI_STREAM_IDS[channel_id], RF_GAINS_dB[channel_id]});
  }
  desc.stream_id      = 0;
  desc.bit_depth      = 16;
  desc.sample_rate_Hz = SRATE;
  desc.center_freq_Hz = 3.5e9;
  desc.stream_id_str  = "test:multi:tx";
  radio_difi_tx_stream tx(desc, notifier);
  ASSERT_TRUE(tx.is_successful());

  // Every channel announces itself with a context packet carrying its own identifier and gain.
  tx.start(0);
  for (unsigned channel_id = 0; channel_id != NOF_CHANNELS; ++channel_id) {
    const std::vector<uint8_t> ctx = recv_packet(channel_id);
    ASSERT_EQ(ctx.size(), DIFI_CONTEXT_PACKET_SIZE) << "Channel " << channel_id;
    EXPECT_EQ(read_u32_be(ctx.data() + STREAM_ID_OFFSET), DIFI_STREAM_IDS[channel_id]);
    const auto rf_gain = static_cast<int16_t>(read_u32_be(ctx.data() + GAINS_OFFSET) & 0xffffU);
    EXPECT_EQ(rf_gain, static_cast<int16_t>(RF_GAINS_dB[channel_id] * GAIN_SCALE));
  }

  // Channel c carries the constant sample (c + 1, -(c + 1)), so a crossed channel shows in the payload.
  std::vector<std::vector<ci16_t>> samples;
  for (unsigned channel_id = 0; channel_id != NOF_CHANNELS; ++channel_id) {
    const auto value = static_cast<int16_t>(channel_id + 1);
    samples.emplace_back(NOF_SAMPLES, ci16_t(value, -value));
  }
  multi_channel_buffer_reader           buf(samples);
  baseband_gateway_transmitter_metadata meta{};
  meta.is_empty = false;
  meta.ts       = 0;
  tx.transmit(buf, meta);

  std::array<std::vector<uint8_t>, NOF_CHANNELS> pkts;
  for (unsigned channel_id = 0; channel_id != NOF_CHANNELS; ++channel_id) {
    pkts[channel_id] = recv_packet(channel_id);
    ASSERT_EQ(pkts[channel_id].size(), DIFI_DATA_HEADER_SIZE + NOF_SAMPLES * 4) << "Channel " << channel_id;
    EXPECT_EQ(read_u32_be(pkts[channel_id].data() + STREAM_ID_OFFSET), DIFI_STREAM_IDS[channel_id]);
    const auto value = static_cast<int16_t>(channel_id + 1);
    EXPECT_EQ(read_i16_iq(pkts[channel_id].data() + DIFI_DATA_HEADER_SIZE), value);
    EXPECT_EQ(read_i16_iq(pkts[channel_id].data() + DIFI_DATA_HEADER_SIZE + 2), -value);
  }
  EXPECT_TRUE(std::equal(pkts[0].begin() + TIMESTAMP_OFFSET,
                         pkts[0].begin() + TIMESTAMP_OFFSET + TIMESTAMP_SIZE,
                         pkts[1].begin() + TIMESTAMP_OFFSET))
      << "Every channel must carry the same timestamp";

  // A gain change goes to its own channel only.
  ASSERT_TRUE(tx.set_gain(1, NEW_RF_GAIN_dB, 0.0));
  const std::vector<uint8_t> ctx = recv_packet(1);
  ASSERT_EQ(ctx.size(), DIFI_CONTEXT_PACKET_SIZE);
  EXPECT_EQ(static_cast<int16_t>(read_u32_be(ctx.data() + GAINS_OFFSET) & 0xffffU),
            static_cast<int16_t>(NEW_RF_GAIN_dB * GAIN_SCALE));
  std::vector<uint8_t> none(65536);
  EXPECT_EQ(rx_socks[0]->try_recv(none.data(), none.size()), 0) << "Channel 0 must not resend its context packet";
  EXPECT_FALSE(tx.set_gain(NOF_CHANNELS, NEW_RF_GAIN_dB, 0.0));

  tx.stop();
}
