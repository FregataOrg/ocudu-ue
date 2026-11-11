// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/adt/strong_type.h"
#include "ocudu/support/math/bit_ops.h"
#include <algorithm>
#include <fmt/format.h>
#include <optional>

namespace ocudu {
namespace ofh {

/// Width of the eAxC identifier in bits, see the eCPRI pc_id field description in O-RAN.WG4.CUS, clause 5.1.3.2.7.
constexpr unsigned EAXC_ID_WIDTH = 16;

/// Maximum value of an eAxC identifier.
constexpr unsigned MAX_EAXC_ID_VALUE = (1u << EAXC_ID_WIDTH) - 1;

/// \brief eAxC identifier, the complete 16-bit value carried by the eCPRI pc_id field.
struct eaxc_id_tag {};
using eaxc_id_t = strong_type<unsigned, eaxc_id_tag, strong_equality, strong_equality_with<unsigned>>;

/// \brief Zero-based index of an eAxC in a per-sector eAxC list of one direction.
///
/// The per-stream runtime state is keyed by this dense index instead of the eAxC identifier.
struct eaxc_index_tag {};
using eaxc_index_t = strong_type<uint8_t, eaxc_index_tag, strong_equality, strong_equality_with<uint8_t>>;

/// \brief Bit widths of the eAxC identifier subfields.
///
/// The DU Port ID is the most significant and the RU Port ID the least significant subfield, see the eAxC_ID
/// description in O-RAN.WG4.CUS, clause 5.1.3.2.7.
struct eaxc_id_bit_layout {
  /// Number of bits of the DU Port ID subfield, the most significant subfield of the identifier.
  unsigned du_port_id_bits;
  /// Number of bits of the BandSector ID subfield.
  unsigned bandsector_id_bits;
  /// Number of bits of the Component Carrier ID subfield.
  unsigned cc_id_bits;
  /// Number of bits of the RU Port ID subfield, the least significant subfield of the identifier.
  unsigned ru_port_id_bits;
};

/// eAxC identifier layout with DU Port, BandSector, CC and RU Port ID subfield widths of 2, 6, 4 and 4 bits, one of
/// the two eAxC identifier layouts defined in O-RAN.WG4.IOT.
inline constexpr eaxc_id_bit_layout EAXC_ID_LAYOUT_2_6_4_4{2, 6, 4, 4};

/// eAxC identifier layout with DU Port, BandSector, CC and RU Port ID subfield widths of 4, 2, 4 and 6 bits, one of
/// the two eAxC identifier layouts defined in O-RAN.WG4.IOT.
inline constexpr eaxc_id_bit_layout EAXC_ID_LAYOUT_4_2_4_6{4, 2, 4, 6};

/// Returns true when the widths of the eAxC identifier subfields sum up to the eAxC identifier width.
constexpr bool is_valid_eaxc_id_bit_layout(const eaxc_id_bit_layout& layout)
{
  // Bound every subfield width before summing: the sum of unsigned widths wraps, so unbounded widths could pass
  // the equality check.
  const auto fits = [](unsigned bits) { return bits <= EAXC_ID_WIDTH; };
  return fits(layout.du_port_id_bits) && fits(layout.bandsector_id_bits) && fits(layout.cc_id_bits) &&
         fits(layout.ru_port_id_bits) &&
         layout.du_port_id_bits + layout.bandsector_id_bits + layout.cc_id_bits + layout.ru_port_id_bits ==
             EAXC_ID_WIDTH;
}

/// \brief Returns true when the given subfield value fits into a subfield of the given width.
constexpr bool fits_in_eaxc_id_subfield(unsigned value, unsigned bits)
{
  return bits <= EAXC_ID_WIDTH && value < (1u << bits);
}

/// \brief Values of the eAxC identifier subfields.
///
/// The complete eAxC identifier is composed from these values with a subfield bit layout.
struct eaxc_id_composition {
  /// Value of the DU Port ID subfield.
  unsigned du_port_id = 0;
  /// Value of the BandSector ID subfield.
  unsigned bandsector_id = 0;
  /// Value of the Component Carrier ID subfield.
  unsigned cc_id = 0;
  /// Value of the RU Port ID subfield.
  unsigned ru_port_id = 0;
};

/// \brief Composes the complete eAxC identifier from the given subfield values using the given layout.
///
/// Subfield values are masked to their layout widths, so an out-of-range value cannot bleed into the adjacent
/// subfields.
constexpr eaxc_id_t to_eaxc_id(const eaxc_id_bit_layout& layout, const eaxc_id_composition& composition)
{
  const unsigned du_port_id    = composition.du_port_id & mask_lsb_ones<unsigned>(layout.du_port_id_bits);
  const unsigned bandsector_id = composition.bandsector_id & mask_lsb_ones<unsigned>(layout.bandsector_id_bits);
  const unsigned cc_id         = composition.cc_id & mask_lsb_ones<unsigned>(layout.cc_id_bits);
  const unsigned ru_port_id    = composition.ru_port_id & mask_lsb_ones<unsigned>(layout.ru_port_id_bits);

  const unsigned du_port_id_offset    = layout.bandsector_id_bits + layout.cc_id_bits + layout.ru_port_id_bits;
  const unsigned bandsector_id_offset = layout.cc_id_bits + layout.ru_port_id_bits;
  const unsigned cc_id_offset         = layout.ru_port_id_bits;

  return eaxc_id_t{(du_port_id << du_port_id_offset) | (bandsector_id << bandsector_id_offset) |
                   (cc_id << cc_id_offset) | ru_port_id};
}

/// \brief Returns the index of the given eAxC in the given eAxC list, or nullopt when the eAxC is not present.
///
/// The lookup is a linear scan of at most MAX_NOF_SUPPORTED_EAXC entries, which is cheaper than maintaining a
/// per-sector lookup table over the 16-bit identifier space.
inline std::optional<eaxc_index_t> position_of_eaxc_in_list(span<const eaxc_id_t> eaxc_list, eaxc_id_t eaxc)
{
  const auto found = std::find(eaxc_list.begin(), eaxc_list.end(), eaxc);
  if (found == eaxc_list.end()) {
    return std::nullopt;
  }

  return eaxc_index_t{static_cast<uint8_t>(std::distance(eaxc_list.begin(), found))};
}

} // namespace ofh
} // namespace ocudu

namespace fmt {
/// Custom formatter of \c ocudu::ofh::eaxc_id_t, printing the identifier value.
template <>
struct formatter<ocudu::ofh::eaxc_id_t> : public formatter<unsigned> {
  template <typename FormatContext>
  auto format(const ocudu::ofh::eaxc_id_t& eaxc, FormatContext& ctx) const
  {
    return formatter<unsigned>::format(eaxc.value(), ctx);
  }
};

/// Custom formatter of \c ocudu::ofh::eaxc_index_t, printing the index value.
template <>
struct formatter<ocudu::ofh::eaxc_index_t> : public formatter<unsigned> {
  template <typename FormatContext>
  auto format(const ocudu::ofh::eaxc_index_t& eaxc_index, FormatContext& ctx) const
  {
    return formatter<unsigned>::format(eaxc_index.value(), ctx);
  }
};

/// \brief Custom formatter of \c ocudu::ofh::eaxc_id_bit_layout, printing the subfield widths separated by slashes.
template <>
struct formatter<ocudu::ofh::eaxc_id_bit_layout> {
  template <typename ParseContext>
  constexpr auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::ofh::eaxc_id_bit_layout& layout, FormatContext& ctx) const
  {
    return format_to(ctx.out(),
                     "{}/{}/{}/{}",
                     layout.du_port_id_bits,
                     layout.bandsector_id_bits,
                     layout.cc_id_bits,
                     layout.ru_port_id_bits);
  }
};

/// \brief Custom formatter of \c ocudu::ofh::eaxc_id_composition, printing the subfield values.
template <>
struct formatter<ocudu::ofh::eaxc_id_composition> {
  template <typename ParseContext>
  constexpr auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const ocudu::ofh::eaxc_id_composition& composition, FormatContext& ctx) const
  {
    return format_to(ctx.out(),
                     "du_port_id={} bandsector_id={} cc_id={} ru_port_id={}",
                     composition.du_port_id,
                     composition.bandsector_id,
                     composition.cc_id,
                     composition.ru_port_id);
  }
};
} // namespace fmt
