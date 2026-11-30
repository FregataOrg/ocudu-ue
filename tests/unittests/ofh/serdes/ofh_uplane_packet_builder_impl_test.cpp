// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ofh_uplane_message_builder_dynamic_compression_impl.h"
#include "ofh_uplane_message_builder_static_compression_impl.h"
#include "tests/unittests/support/compare_sequences.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ofh/compression/iq_compressor.h"
#include "ocudu/ran/resource_block.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;

namespace {

/// IQ compressor spy that writes a known byte pattern and records its calls.
class iq_compressor_spy : public iq_compressor
{
public:
  /// Arguments of one compression call.
  struct spy_call_entry {
    ru_compression_params params;
    const cbf16_t*        iq_data;
    unsigned              nof_iq_samples;
  };

  void compress(span<uint8_t> buffer, span<const cbf16_t> iq_data, const ru_compression_params& params) override
  {
    fill_pattern(buffer, calls.size());
    calls.push_back({params, iq_data.data(), static_cast<unsigned>(iq_data.size())});
  }

  /// Fills the buffer with the pattern written by the call with the given index.
  static void fill_pattern(span<uint8_t> buffer, unsigned call_index)
  {
    for (unsigned i = 0, e = buffer.size(); i != e; ++i) {
      buffer[i] = static_cast<uint8_t>(call_index * 0x40 + i);
    }
  }

  std::vector<spy_call_entry> calls;
};

/// Fixture owning the compressor spy and the U-Plane message builder under test.
template <typename Builder>
class uplane_builder_fixture : public ::testing::Test
{
protected:
  /// Builds a message into a zeroed buffer of the given size.
  unsigned build(span<const uplane_section_tx_params> sections, const uplane_message_params& params, unsigned size)
  {
    result_packet.assign(size, 0);
    return builder.build_message(result_packet, params, sections);
  }

  iq_compressor_spy    compressor;
  Builder              builder{ocudulog::fetch_basic_logger("TEST"), compressor};
  std::vector<uint8_t> result_packet;
};

using ofh_uplane_dynamic_builder_test = uplane_builder_fixture<ofh_uplane_message_builder_dynamic_compression_impl>;
using ofh_uplane_static_builder_test  = uplane_builder_fixture<ofh_uplane_message_builder_static_compression_impl>;

} // namespace

/// Size in Bytes of one PRB with 16 bit uncompressed IQ samples.
static constexpr unsigned PRB_SIZE_NONE_16 = 48;
/// Size in Bytes of one PRB with 9 bit BFP compressed IQ samples.
static constexpr unsigned PRB_SIZE_BFP_9 = 28;

/// Appends the IQ payload written by the compressor spy call with the given index.
static void append_payload(std::vector<uint8_t>& packet, unsigned call_index, unsigned nof_bytes)
{
  std::vector<uint8_t> payload(nof_bytes);
  iq_compressor_spy::fill_pattern(payload, call_index);
  packet.insert(packet.end(), payload.begin(), payload.end());
}

/// Returns the message header used by the multi-section tests: downlink, SFN 2, subframe 3, slot 1, symbol 5.
static uplane_message_params build_message_params()
{
  return uplane_message_params{
      .direction    = data_direction::downlink,
      .slot         = slot_point(1, 2, 7),
      .filter_index = filter_index_type::standard_channel_filter,
      .symbol_id    = 5,
  };
}

/// Returns a section header with every RB used and the current symbol number.
static uplane_section_header
build_section_header(unsigned section_id, unsigned start_prb, unsigned nof_prbs, ru_compression_params comp)
{
  return uplane_section_header{
      .section_id                = section_id,
      .is_every_rb_used          = true,
      .use_current_symbol_number = true,
      .start_prb                 = start_prb,
      .nof_prbs                  = nof_prbs,
      .ud_comp_hdr               = comp,
  };
}

/// Checks that each compressor call received the IQ samples and compression of the matching section.
static error_type<std::string> check_compressor_calls(const iq_compressor_spy&             spy,
                                                      span<const uplane_section_tx_params> sections)
{
  if (spy.calls.size() != sections.size()) {
    return make_unexpected(
        fmt::format("Compressor called '{}' times, expected '{}'", spy.calls.size(), sections.size()));
  }
  for (unsigned i = 0, e = sections.size(); i != e; ++i) {
    const auto&                  spy_entry = spy.calls[i];
    const ru_compression_params& comp      = sections[i].header.ud_comp_hdr;
    // Check IQ data.
    if (spy_entry.iq_data != sections[i].iq.data() || spy_entry.nof_iq_samples != sections[i].iq.size()) {
      return make_unexpected(fmt::format("Section '{}': compressor received the wrong IQ samples", i));
    }
    // Check compression params.
    if (spy_entry.params.type != comp.type || spy_entry.params.data_width != comp.data_width) {
      return make_unexpected(fmt::format("Section '{}': compressor received compression '{}' with bitwidth '{}', "
                                         "expected '{}' with bitwidth '{}'",
                                         i,
                                         to_string(spy_entry.params.type),
                                         spy_entry.params.data_width,
                                         to_string(comp.type),
                                         comp.data_width));
    }
  }
  return default_success_t{};
}

TEST(ofh_uplane_packet_builder_impl_test, header_size_helpers_match_spec)
{
  iq_compressor_spy                                   compressor;
  ofh_uplane_message_builder_static_compression_impl  static_builder(ocudulog::fetch_basic_logger("TEST"), compressor);
  ofh_uplane_message_builder_dynamic_compression_impl dynamic_builder(ocudulog::fetch_basic_logger("TEST"), compressor);

  ru_compression_params bfp           = {compression_type::BFP, 9};
  ru_compression_params bfp_selective = {compression_type::bfp_selective, 9};

  ASSERT_EQ(static_builder.get_section_header_size(bfp).value(), 4);
  ASSERT_EQ(static_builder.get_header_size(bfp).value(), 8);
  ASSERT_EQ(static_builder.get_section_header_size(bfp_selective).value(), 6);
  ASSERT_EQ(dynamic_builder.get_section_header_size(bfp).value(), 6);
  ASSERT_EQ(dynamic_builder.get_header_size(bfp).value(), 10);
  ASSERT_EQ(dynamic_builder.get_section_header_size(bfp_selective).value(), 8);
}

TEST_F(ofh_uplane_dynamic_builder_test, build_multi_section_dynamic_compression_packet)
{
  // Handcrafted and verified with the Wireshark 4.6 O-RAN dissector.
  std::vector<uint8_t> packet = {
      // Common header: downlink, frame 2, subframe 3, slot 1, symbol 5.
      0x90,
      0x02,
      0x30,
      0x45,
      // Section 291: every RB, current symbol, start PRB 260, 2 PRBs, no compression 16 bit.
      0x12,
      0x31,
      0x04,
      0x02,
      0x00,
      0x00,
  };
  append_payload(packet, 0, 2 * PRB_SIZE_NONE_16);

  // Section 4095: every other RB, increment symbol, start PRB 0, 1 PRB, BFP 9 bit.
  packet.insert(packet.end(), {0xff, 0xfc, 0x00, 0x01, 0x91, 0x00});
  append_payload(packet, 1, PRB_SIZE_BFP_9);

  // Section 5: every RB, current symbol, start PRB 272, 3 PRBs, no compression 16 bit.
  packet.insert(packet.end(), {0x00, 0x51, 0x10, 0x03, 0x00, 0x00});
  append_payload(packet, 2, 3 * PRB_SIZE_NONE_16);

  ru_compression_params none_16 = {compression_type::none, 16};
  ru_compression_params bfp_9   = {compression_type::BFP, 9};

  std::vector<cbf16_t> iq_0(2 * NOF_SUBCARRIERS_PER_RB);
  std::vector<cbf16_t> iq_1(1 * NOF_SUBCARRIERS_PER_RB);
  std::vector<cbf16_t> iq_2(3 * NOF_SUBCARRIERS_PER_RB);

  uplane_section_header header_1     = build_section_header(4095, 0, 1, bfp_9);
  header_1.is_every_rb_used          = false;
  header_1.use_current_symbol_number = false;

  std::vector<uplane_section_tx_params> sections = {
      {build_section_header(291, 260, 2, none_16), iq_0},
      {header_1, iq_1},
      {build_section_header(5, 272, 3, none_16), iq_2},
  };

  // Call the OFH U-Plane builder.
  unsigned nof_bytes = build(sections, build_message_params(), packet.size());

  // Compare the result with the test packet.
  ASSERT_EQ(nof_bytes, packet.size());
  error_type<std::string> compare_result =
      compare_sequences(span<const uint8_t>(result_packet), span<const uint8_t>(packet));
  ASSERT_TRUE(compare_result.has_value()) << compare_result.error();
  error_type<std::string> calls_result = check_compressor_calls(compressor, sections);
  ASSERT_TRUE(calls_result.has_value()) << calls_result.error();
}

TEST_F(ofh_uplane_static_builder_test, build_multi_section_static_compression_packet)
{
  // Handcrafted and verified with the Wireshark 4.6 O-RAN dissector.
  std::vector<uint8_t> packet = {
      // Common header: downlink, frame 2, subframe 3, slot 1, symbol 5.
      0x90,
      0x02,
      0x30,
      0x45,
      // Section 1: every RB, current symbol, start PRB 0, 2 PRBs.
      0x00,
      0x10,
      0x00,
      0x02,
  };
  append_payload(packet, 0, 2 * PRB_SIZE_BFP_9);

  // Section 2: every RB, current symbol, start PRB 100, 1 PRB.
  packet.insert(packet.end(), {0x00, 0x20, 0x64, 0x01});
  append_payload(packet, 1, PRB_SIZE_BFP_9);

  ru_compression_params bfp_9 = {compression_type::BFP, 9};
  std::vector<cbf16_t>  iq_0(2 * NOF_SUBCARRIERS_PER_RB);
  std::vector<cbf16_t>  iq_1(1 * NOF_SUBCARRIERS_PER_RB);

  std::vector<uplane_section_tx_params> sections = {
      {build_section_header(1, 0, 2, bfp_9), iq_0},
      {build_section_header(2, 100, 1, bfp_9), iq_1},
  };

  // Call the OFH U-Plane builder.
  unsigned nof_bytes = build(sections, build_message_params(), packet.size());

  // Compare the result with the test packet.
  ASSERT_EQ(nof_bytes, packet.size());
  error_type<std::string> compare_result =
      compare_sequences(span<const uint8_t>(result_packet), span<const uint8_t>(packet));
  ASSERT_TRUE(compare_result.has_value()) << compare_result.error();
  error_type<std::string> calls_result = check_compressor_calls(compressor, sections);
  ASSERT_TRUE(calls_result.has_value()) << calls_result.error();
}

TEST_F(ofh_uplane_dynamic_builder_test, section_with_more_than_255_prbs_encodes_zero_nof_prbs)
{
  unsigned             nof_prbs = 273;
  std::vector<cbf16_t> iq(nof_prbs * NOF_SUBCARRIERS_PER_RB);

  uplane_section_tx_params section = {build_section_header(0, 0, nof_prbs, {compression_type::none, 16}), iq};

  // 10 bytes is Common header (4) + section header with udCompHdr (6).
  // Call the OFH U-Plane builder.
  unsigned nof_bytes = build({&section, 1}, build_message_params(), 10 + nof_prbs * PRB_SIZE_NONE_16);

  ASSERT_EQ(nof_bytes, result_packet.size());
  // Section header: section 0, start PRB 0, numPrbu 0, no compression 16 bit.
  std::vector<uint8_t> expected_section_header = {0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
  // Skip 4 bytes of common header and compare the section header.
  error_type<std::string> compare_result =
      compare_sequences(span<const uint8_t>(result_packet).subspan(4, expected_section_header.size()),
                        span<const uint8_t>(expected_section_header));
  ASSERT_TRUE(compare_result.has_value()) << compare_result.error();
}

#ifdef ASSERTS_ENABLED
TEST_F(ofh_uplane_dynamic_builder_test, build_message_without_sections_should_fail)
{
  ASSERT_DEATH(build({}, build_message_params(), 1024), "A User-Plane message must contain at least one section");
}

TEST_F(ofh_uplane_dynamic_builder_test, build_message_with_section_id_overflow_should_fail)
{
  std::vector<cbf16_t>     iq(NOF_SUBCARRIERS_PER_RB);
  uplane_section_tx_params section = {build_section_header(4096, 0, 1, {compression_type::none, 16}), iq};

  ASSERT_DEATH(build({&section, 1}, build_message_params(), 1024), "Section identifier '4096' must not exceed '4095'");
}

TEST_F(ofh_uplane_dynamic_builder_test, build_message_with_zero_prbs_should_fail)
{
  uplane_section_tx_params section = {build_section_header(0, 0, 0, {compression_type::none, 16}), {}};

  ASSERT_DEATH(build({&section, 1}, build_message_params(), 1024), "Section must contain at least one PRB");
}

TEST_F(ofh_uplane_dynamic_builder_test, build_message_with_prbs_out_of_range_should_fail)
{
  std::vector<cbf16_t>     iq(2 * NOF_SUBCARRIERS_PER_RB);
  uplane_section_tx_params section = {build_section_header(0, 274, 2, {compression_type::none, 16}), iq};

  ASSERT_DEATH(build({&section, 1}, build_message_params(), 1024),
               "Section PRB range '\\[274, 276\\)' must not exceed '275' PRBs");
}

TEST_F(ofh_uplane_dynamic_builder_test, build_message_with_iq_size_mismatch_should_fail)
{
  std::vector<cbf16_t>     iq(NOF_SUBCARRIERS_PER_RB);
  uplane_section_tx_params section = {build_section_header(0, 0, 2, {compression_type::none, 16}), iq};

  ASSERT_DEATH(build({&section, 1}, build_message_params(), 1024),
               "The number of PRBs derived from the IQ samples is '1' and requested number of PRBs to pack is '2'");
}

TEST_F(ofh_uplane_dynamic_builder_test, build_message_in_small_buffer_should_fail)
{
  // Common header, section header and one 16 bit uncompressed PRB need 58 Bytes.
  std::vector<cbf16_t>     iq(NOF_SUBCARRIERS_PER_RB);
  uplane_section_tx_params section = {build_section_header(0, 0, 1, {compression_type::none, 16}), iq};

  ASSERT_DEATH(build({&section, 1}, build_message_params(), 57),
               "Buffer size '57' bytes must fit the User-Plane message of '58' bytes");
}

TEST_F(ofh_uplane_static_builder_test, build_static_message_with_different_compressions_should_fail)
{
  std::vector<cbf16_t>                  iq(NOF_SUBCARRIERS_PER_RB);
  std::vector<uplane_section_tx_params> sections = {{build_section_header(0, 0, 1, {compression_type::none, 16}), iq},
                                                    {build_section_header(1, 1, 1, {compression_type::BFP, 9}), iq}};

  ASSERT_DEATH(build(sections, build_message_params(), 1024),
               "All the sections must share the same compression when the static IQ format is configured");
}
#endif
