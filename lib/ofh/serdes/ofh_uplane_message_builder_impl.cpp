// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ofh_uplane_message_builder_impl.h"
#include "../serdes/ofh_cuplane_constants.h"
#include "../support/network_order_binary_serializer.h"
#include "ocudu/ofh/compression/compression_properties.h"
#include "ocudu/ofh/compression/iq_compressor.h"
#include "ocudu/ran/resource_block.h"

using namespace ocudu;
using namespace ofh;

/// Size of the User-Plane common header (data direction to symbol identifier), see O-RAN.WG4.CUS, 8.3.1.
static constexpr units::bytes UPLANE_COMMON_HEADER_SIZE{4};

/// Size of the User-Plane section header fields (sectionId to numPrbu), without udCompHdr and udCompLen.
static constexpr units::bytes UPLANE_SECTION_HEADER_SIZE{4};

/// Encodes data direction, payload version and filter index.
static uint8_t encode_data_direction(const uplane_message_params& params)
{
  uint8_t octet = 0;
  // Data direction; offset: 7, 1 bit long.
  octet |= uint8_t(to_underlying(params.direction)) << 7u;
  // Payload version; offset: 4, 3 bits long.
  octet |= uint8_t(OFH_PAYLOAD_VERSION) << 4u;
  // Filter index; offset: 0, 4 bits long.
  octet |= uint8_t(to_underlying(params.filter_index)) & 0xf;

  return octet;
}

/// Encodes subframe index and MSB bits of slot index.
static uint8_t encode_subframe_and_slot(slot_point slot)
{
  uint8_t octet = 0;
  // Subframe index; offset: 4, 4 bits long.
  octet |= uint8_t(slot.subframe_index()) << 4u;
  // Four MSBs of the slot index within 1ms subframe; offset: 4, 6 bits long.
  octet |= uint8_t(slot.subframe_slot_index() >> 2u);

  return octet;
}

/// Encodes remaining LSB bits of the slot index and then symbol index.
static uint8_t encode_slot_lsb_and_symbol(const uplane_message_params& params)
{
  uint8_t octet = 0;
  octet |= uint8_t(params.slot.subframe_slot_index() & 0x3) << 6u;
  octet |= uint8_t(params.symbol_id);

  return octet;
}

/// Encodes and returns the 4 LSB bits of the section id, the rb bit, the symInc bit and the 2 MSB bits of start PRB.
static uint8_t encode_sect_id_rb_symbols(const uplane_section_header& header)
{
  rb_id_type       rb      = header.is_every_rb_used ? rb_id_type::every_rb_used : rb_id_type::every_other_rb_used;
  symbol_incr_type sym_inc = header.use_current_symbol_number ? symbol_incr_type::current_symbol_number
                                                              : symbol_incr_type::increment_current_symbol_number;

  uint8_t octet = 0;
  octet |= uint8_t(header.section_id & 0xf) << 4u;
  octet |= uint8_t(to_underlying(rb)) << 3u;
  octet |= uint8_t(to_underlying(sym_inc)) << 2u;
  octet |= uint8_t(header.start_prb >> 8u) & 0x3;

  return octet;
}

/// Writes radio application header to the output buffer.
static void build_radio_app_header(network_order_binary_serializer& serializer, const uplane_message_params& params)
{
  // Data direction + payload version + filter index (1 Byte).
  serializer.write(encode_data_direction(params));

  // Write FrameId (1 Byte) - a counter for 10 ms frames (wrapping period 2.56 seconds), range [0, 256].
  serializer.write(uint8_t(params.slot.sfn()));

  // Write subframe and slot index (1 Byte).
  serializer.write(encode_subframe_and_slot(params.slot));

  // Write 2 LSBs of slot index and symbol index.
  serializer.write(encode_slot_lsb_and_symbol(params));
}

/// Writes section header fields from sectionId to numPrbu to the output buffer.
static void build_section_header(network_order_binary_serializer& serializer, const uplane_section_header& header)
{
  // Write 8 MSBs of section ID.
  serializer.write(uint8_t(header.section_id >> 4u));

  // Write 4 LSBs of section ID, rb, symInc and 2 MSB bits of start PRB.
  serializer.write(encode_sect_id_rb_symbols(header));

  // Write remaining LSBs of start PRB.
  serializer.write(uint8_t(header.start_prb));

  // Write number of PRBs, 0 signals more than 255 PRBs.
  serializer.write(uint8_t((header.nof_prbs > std::numeric_limits<uint8_t>::max()) ? 0 : header.nof_prbs));
}

/// Returns true when both compression parameters are equal.
static bool is_same_compression(const ru_compression_params& lhs, const ru_compression_params& rhs)
{
  return lhs.type == rhs.type && lhs.data_width == rhs.data_width;
}

/// Checks the validity of the given section parameters.
static void assert_section_params(const uplane_section_tx_params& section)
{
  const uplane_section_header& header = section.header;
  ocudu_assert(header.section_id <= MAX_SECTION_ID_VALUE,
               "Section identifier '{}' must not exceed '{}'",
               header.section_id,
               MAX_SECTION_ID_VALUE);
  ocudu_assert(header.nof_prbs != 0, "Section must contain at least one PRB");
  ocudu_assert(header.start_prb + header.nof_prbs <= MAX_NOF_PRBS,
               "Section PRB range '[{}, {})' must not exceed '{}' PRBs",
               header.start_prb,
               header.start_prb + header.nof_prbs,
               MAX_NOF_PRBS);
  ocudu_assert(section.iq.size() == header.nof_prbs * NOF_SUBCARRIERS_PER_RB,
               "The number of PRBs derived from the IQ samples is '{}' and requested number of PRBs to pack is '{}'",
               section.iq.size() / NOF_SUBCARRIERS_PER_RB,
               header.nof_prbs);
}

units::bytes uplane_message_builder_impl::get_header_size(const ru_compression_params& params) const
{
  return UPLANE_COMMON_HEADER_SIZE + get_section_header_size(params);
}

units::bytes uplane_message_builder_impl::get_section_header_size(const ru_compression_params& params) const
{
  // Size of the udCompHdr and reserved fields.
  static constexpr units::bytes UD_COMP_HDR_SIZE{2};

  // Size of the udCompLen field.
  static constexpr units::bytes UD_COMP_LEN_SIZE{2};

  units::bytes hdr_size = UPLANE_SECTION_HEADER_SIZE;
  if (ud_comp_hdr_present) {
    hdr_size += UD_COMP_HDR_SIZE;
  }
  if (params.type == compression_type::bfp_selective || params.type == compression_type::mod_selective) {
    hdr_size += UD_COMP_LEN_SIZE;
  }

  return hdr_size;
}

void uplane_message_builder_impl::serialize_section(network_order_binary_serializer& serializer,
                                                    const uplane_section_tx_params&  section)
{
  const uplane_section_header& header       = section.header;
  const ru_compression_params& compr_params = header.ud_comp_hdr;

  if (OCUDU_UNLIKELY(logger.debug.enabled())) {
    logger.debug("Packing section '{}' with '{}' PRBs inside a User-Plane message using compression type '{}' and "
                 "bitwidth '{}'",
                 header.section_id,
                 header.nof_prbs,
                 to_string(compr_params.type),
                 compr_params.data_width);
  }

  build_section_header(serializer, header);

  // Serialize compression header.
  serialize_compression_header(serializer, compr_params);

  if (ud_comp_length_support) {
    // The udCompLen field shall only be present for the following compression methods:
    // "BFP + selective RE sending" or "Modulation compression + selective RE sending".
    if (compr_params.type == compression_type::bfp_selective || compr_params.type == compression_type::mod_selective) {
      units::bits prb_iq_data_size_bits(NOF_SUBCARRIERS_PER_RB * 2U * compr_params.data_width);
      uint16_t    udCompLen = prb_iq_data_size_bits.round_up_to_bytes().value();
      serializer.write(udCompLen);
    }
  }

  // Size in bytes of one compressed PRB using the given compression parameters.
  units::bytes prb_size           = get_compressed_prb_size(compr_params);
  units::bytes bytes_to_serialize = prb_size * header.nof_prbs;

  span<uint8_t> compr_prb_view = serializer.get_view_and_advance(bytes_to_serialize.value());
  compressor.compress(compr_prb_view, section.iq, compr_params);
}

unsigned uplane_message_builder_impl::build_message(span<uint8_t>                        buffer,
                                                    const uplane_message_params&         params,
                                                    span<const uplane_section_tx_params> sections)
{
  ocudu_assert(!sections.empty(), "A User-Plane message must contain at least one section");

  units::bytes message_size = UPLANE_COMMON_HEADER_SIZE;
  for (const uplane_section_tx_params& section : sections) {
    assert_section_params(section);
    ocudu_assert(ud_comp_hdr_present ||
                     is_same_compression(section.header.ud_comp_hdr, sections.front().header.ud_comp_hdr),
                 "All the sections must share the same compression when the static IQ format is configured");

    const ru_compression_params& compr_params = section.header.ud_comp_hdr;
    message_size +=
        get_section_header_size(compr_params) + get_compressed_prb_size(compr_params) * section.header.nof_prbs;
  }

  ocudu_assert(buffer.size() >= message_size.value(),
               "Buffer size '{}' bytes must fit the User-Plane message of '{}' bytes",
               buffer.size(),
               message_size.value());

  network_order_binary_serializer serializer(buffer.data());

  build_radio_app_header(serializer, params);
  for (const uplane_section_tx_params& section : sections) {
    serialize_section(serializer, section);
  }

  return serializer.get_offset();
}
