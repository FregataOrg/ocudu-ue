// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_encoder_packed_impl.h"
#include "../ldpc_graph_impl.h"
#include "../ldpc_luts_impl.h"
#include "ocudu/ocuduvec/bit.h"

namespace ocudu::ldpc::packed {

const ldpc_encoder_buffer& ldpc_encoder_packed_impl::encode(const bit_buffer&                  input,
                                                            const ldpc_encoder::configuration& cfg)
{
  const auto     num_bits  = static_cast<unsigned>(input.size());
  const unsigned num_bytes = (num_bits + 7U) / 8U;
  ocuduvec::reverse_bits_per_byte(m_input_dv.data(), input.get_buffer().data(), num_bytes);
  m_input_dv.resize(num_bits);

  encodeCodeBlockCore(cfg, m_input_dv);

  static constexpr unsigned base_total_cols[2] = {66, 50};
  const unsigned            bg_idx             = (cfg.base_graph == ldpc_base_graph_type::BG1) ? 0 : 1;
  codeblock_len_                               = base_total_cols[bg_idx] * static_cast<unsigned>(cfg.lifting_size);

  return *this;
}

void ldpc_encoder_packed_impl::write_codeblock(span<uint8_t> data, unsigned offset) const
{
  m_temp_dv.zero(data.size());
  bool ok = write_codeblock(m_temp_dv, offset, data.size());
  ocudu_assert(ok, "Packed LDPC write_codeblock path is unavailable.");
  uint8_t* ptr       = m_temp_dv.data();
  unsigned num_bytes = (data.size() + 7U) / 8U;
  ocuduvec::reverse_bits_per_byte({ptr, num_bytes});
  bit_buffer packed = bit_buffer::from_bytes({ptr, num_bytes}).first(data.size());
  ocuduvec::bit_unpack(data, packed);
}

uint32_t ldpc_encoder_packed_impl::getCoreRegionBits() const
{
  return (Kbase() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes) * m_Zc;
}

void ldpc_encoder_packed_impl::init_state(const ocudu::ldpc_encoder::configuration& cfg)
{
  m_bg  = (cfg.base_graph == ocudu::ldpc_base_graph_type::BG1) ? 1u : 2u;
  m_Zc  = static_cast<uint16_t>(cfg.lifting_size);
  m_iLS = ocudu::ldpc::get_lifting_index(cfg.lifting_size);

  const uint32_t bytes_per_zc = m_Zc / 8;
  for (uint32_t col = 0; col != (ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M) + ocudu::ldpc::bg_hr_parity_nodes;
       ++col) {
    m_per_col_byte_offset[col] = col * bytes_per_zc;
  }

  const uint8_t  pos  = ocudu::ldpc::get_lifting_size_position(cfg.lifting_size);
  const unsigned skip = (m_bg == 2) ? ocudu::ldpc::NOF_LIFTING_SIZES : 0;
  m_current_graph     = &ocudu::ldpc::graph_array[skip + pos];
}

} // namespace ocudu::ldpc::packed
