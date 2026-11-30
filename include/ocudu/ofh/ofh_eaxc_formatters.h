// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ofh_eaxc.h"
#include <fmt/format.h>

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
