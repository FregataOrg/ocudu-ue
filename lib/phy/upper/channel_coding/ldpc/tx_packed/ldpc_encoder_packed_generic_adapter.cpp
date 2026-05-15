// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Packed LDPC encoder adapter — generic (non-SIMD) variant.

#include "ldpc_encoder_buffer_packed.h"
#include "ldpc_encoder_packed_generic.h"
#include "ldpc_packed_bit_utils.h"
#include "ldpc_packed_helpers.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed_adapter.h"

using namespace ocudu;

struct ldpc_encoder_packed_generic_adapter::impl {
  ldpcrt::ldpc_encoder_packed_generic encoder;
  ldpcrt::ldpc_encoder_parameters     enc_params{};
  ldpcrt::ldpc_packed_bits            input_dv{ldpcrt::ldpc_parameters::MAX_CB_BUFFER_SIZE};
  ldpc_encoder_buffer_packed          out_buffer;

  // Cache for config-change detection.
  ldpc_base_graph_type last_bg      = ldpc_base_graph_type::BG1;
  ldpc::lifting_size_t last_ls      = ldpc::LS2;
  bool                 params_dirty = true;
};

ldpc_encoder_packed_generic_adapter::ldpc_encoder_packed_generic_adapter() : pimpl_(std::make_unique<impl>()) {}

ldpc_encoder_packed_generic_adapter::~ldpc_encoder_packed_generic_adapter() = default;

const ldpc_encoder_buffer& ldpc_encoder_packed_generic_adapter::encode(const bit_buffer&    input,
                                                                       const configuration& cfg)
{
  auto& d = *pimpl_;

  // Rebuild parameters only when configuration changes.
  const bool cfg_changed = (cfg.base_graph != d.last_bg) || (cfg.lifting_size != d.last_ls) || d.params_dirty;
  if (cfg_changed) {
    d.enc_params   = ldpc_packed_helpers::make_encoder_parameters(cfg);
    d.last_bg      = cfg.base_graph;
    d.last_ls      = cfg.lifting_size;
    d.params_dirty = false;
  }

  // Convert MSB-first bit_buffer → LSB-first ldpc_packed_bits.
  const unsigned num_bits  = input.size();
  const unsigned num_bytes = (num_bits + 7) / 8;
  ldpc_bit::reverse_bits_per_byte(d.input_dv.getDataPtr(), input.get_buffer().data(), num_bytes);
  d.input_dv.setNumOfBits(num_bits);

  // Run the packed encoder (internally handles init when params change).
  d.encoder.encodeCodeBlockCore(d.enc_params, d.input_dv);

  // Expose the result through the buffer interface.
  const unsigned cb_len = ldpc_packed_helpers::bg_N_short(cfg.base_graph) * static_cast<unsigned>(cfg.lifting_size);
  d.out_buffer.set(&d.encoder, cb_len);

  return d.out_buffer;
}
