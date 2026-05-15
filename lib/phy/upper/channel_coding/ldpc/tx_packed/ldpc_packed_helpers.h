// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Shared helpers for packed LDPC encoder/rate-matcher adapters.
///
/// Parameter conversion (OCUDU config → ldpcrt::ldpc_parameters), lifting-size
/// set-index computation, and k0 calculation.
#pragma once

#include "../ldpc_luts_impl.h"
#include "ldpc_parameters.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder.h"
#include "ocudu/phy/upper/codeblock_metadata.h"
#include "ocudu/ran/sch/modulation_scheme.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ocudu {
namespace ldpc_packed_helpers {

/// Base-graph dimensions (TS 38.212 Table 5.3.2-1).
static constexpr unsigned base_info_cols[2]  = {22, 10}; ///< Systematic columns: BG1, BG2.
static constexpr unsigned base_total_cols[2] = {66, 50}; ///< Total columns:      BG1, BG2.

/// Return the total number of base-graph columns for the given base graph.
inline unsigned bg_N_short(ldpc_base_graph_type bg)
{
  return base_total_cols[(bg == ldpc_base_graph_type::BG1) ? 0 : 1];
}

/// Build the minimal ldpc_encoder_parameters from an OCUDU encoder configuration.
inline ldpcrt::ldpc_encoder_parameters make_encoder_parameters(const ldpc_encoder::configuration& cfg)
{
  const uint16_t bg  = (cfg.base_graph == ldpc_base_graph_type::BG1) ? 1 : 2;
  const uint16_t Zc  = static_cast<uint16_t>(cfg.lifting_size);
  const unsigned iLS = ldpc::get_lifting_index(static_cast<ldpc::lifting_size_t>(Zc));
  return {Zc, bg, iLS};
}

/// Compute k0 starting position (TS 38.212 Table 5.4.2.1-2).
inline unsigned calc_k0(unsigned rv, unsigned Ncb, unsigned Zc, unsigned bg)
{
  static constexpr unsigned num_table[2][4] = {{0, 17, 33, 56}, {0, 13, 25, 43}};
  unsigned                  num             = num_table[bg - 1][rv];
  unsigned                  denom           = base_total_cols[bg - 1];
  return static_cast<unsigned>(Zc * std::floor(static_cast<double>(num * Ncb) / static_cast<double>(denom * Zc)));
}

/// Build the minimal ldpc_rate_matcher_parameters from OCUDU codeblock metadata.
inline ldpcrt::ldpc_rate_matcher_parameters make_rate_matcher_parameters(const codeblock_metadata& cfg,
                                                                         unsigned                  output_bits)
{
  const unsigned bg  = (cfg.tb_common.base_graph == ldpc_base_graph_type::BG1) ? 1 : 2;
  const uint16_t Zc  = static_cast<uint16_t>(cfg.tb_common.lifting_size);
  const unsigned K   = base_info_cols[bg - 1] * Zc;
  const unsigned N   = base_total_cols[bg - 1] * Zc;
  const unsigned Ncb = (cfg.tb_common.Nref > 0) ? std::min(static_cast<unsigned>(cfg.tb_common.Nref), N) : N;

  return {output_bits,
          static_cast<uint8_t>(get_bits_per_symbol(cfg.tb_common.mod)),
          calc_k0(cfg.tb_common.rv, Ncb, Zc, bg),
          Ncb,
          (K - cfg.cb_specific.nof_filler_bits) - 2u * Zc,
          cfg.cb_specific.nof_filler_bits};
}

} // namespace ldpc_packed_helpers
} // namespace ocudu
