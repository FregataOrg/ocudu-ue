// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ldpc_encoder_packed_impl.h"
#include "../ldpc_graph_impl.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/ocuduvec/copy.h"

namespace ocudu::ldpc::packed {

inline uint64_t mask_for_z(uint16_t zc)
{
  uint8_t        bytes[sizeof(uint64_t)] = {0};
  const uint16_t full_bytes              = static_cast<uint16_t>(zc / 8U);
  const uint16_t rem_bits                = static_cast<uint16_t>(zc % 8U);

  for (uint16_t i = 0; i != full_bytes; ++i) {
    bytes[i] = 0xFFU;
  }
  if (rem_bits != 0U) {
    bytes[full_bytes] = static_cast<uint8_t>(0xFFU << (8U - rem_bits));
  }

  uint64_t mask = 0;
  std::memcpy(&mask, bytes, sizeof(mask));
  return mask;
}

inline void append_bits_msb(ocudu::bit_buffer& dest, const uint8_t* src, uint32_t src_bit_off, uint32_t nof_bits)
{
  dest.append_bits(src, nof_bits, src_bit_off);
}

inline uint64_t circshift_leq64(uint64_t data, uint16_t num_bit_positions, uint16_t zc, uint64_t mask)
{
  const uint16_t shift = (zc == 0) ? 0 : static_cast<uint16_t>(num_bit_positions % zc);
  if (shift == 0) {
    return data & mask;
  }

  union {
    uint64_t u64;
    uint8_t  bytes[sizeof(uint64_t)];
  } src = {.u64 = data}, out = {.u64 = 0};

  bit_buffer src_bits = bit_buffer::from_bytes(span<uint8_t>(src.bytes, sizeof(src.bytes))).first(zc);
  bit_buffer out_bits = bit_buffer::from_bytes(span<uint8_t>(out.bytes, sizeof(out.bytes))).first(zc);
  out_bits.resize(0);
  out_bits.append_bits(src_bits, zc - shift, shift);
  out_bits.append_bits(src_bits, shift, 0);

  return out.u64;
}

void compute_high_rate_unaligned(high_rate_option mode,
                                 uint16_t         zc,
                                 uint64_t         z_mask,
                                 uint64_t         d0,
                                 uint64_t         d1,
                                 uint64_t         d2,
                                 uint64_t         d3,
                                 uint64_t         parity[ocudu::ldpc::bg_hr_parity_nodes])
{
  if (mode == BG1_I6) {
    uint64_t out0     = d0 ^ d1 ^ d2 ^ d3;
    uint16_t rotation = static_cast<uint16_t>(zc - (105 % zc));
    out0              = circshift_leq64(out0, rotation, zc, z_mask);
    uint64_t out1     = out0 ^ d0;
    uint64_t out3     = out0 ^ d3;
    uint64_t out2     = out3 ^ d2;
    parity[0]         = out0;
    parity[1]         = out1;
    parity[2]         = out2;
    parity[3]         = out3;
    return;
  }

  if (mode == BG1_OTHER) {
    uint64_t out0 = d0 ^ d1 ^ d2 ^ d3;
    uint64_t tmp  = circshift_leq64(out0, 1, zc, z_mask);
    uint64_t out3 = tmp ^ d3;
    uint64_t out1 = tmp ^ d0;
    uint64_t out2 = out3 ^ d2;
    parity[0]     = out0;
    parity[1]     = out1;
    parity[2]     = out2;
    parity[3]     = out3;
    return;
  }

  if (mode == BG2_I3_7) {
    uint64_t out0 = d0 ^ d2;
    out0 ^= d1;
    out0 ^= d3;
    uint64_t tmp  = circshift_leq64(out0, 1, zc, z_mask);
    uint64_t out1 = d0 ^ tmp;
    uint64_t out2 = out1 ^ d1;
    uint64_t out3 = tmp ^ d3;
    parity[0]     = out0;
    parity[1]     = out1;
    parity[2]     = out2;
    parity[3]     = out3;
    return;
  }

  uint16_t rotation = static_cast<uint16_t>(zc - 1);
  uint64_t out0     = d0 ^ d2;
  out0 ^= d1;
  out0 ^= d3;
  out0          = circshift_leq64(out0, rotation, zc, z_mask);
  uint64_t out1 = out0 ^ d0;
  uint64_t out2 = out1 ^ d1;
  uint64_t out3 = out0 ^ d3;
  parity[0]     = out0;
  parity[1]     = out1;
  parity[2]     = out2;
  parity[3]     = out3;
}

// --- ldpc_encoder interface ---
const ldpc_encoder_buffer& ldpc_encoder_packed_impl::encode(const bit_buffer&                  input,
                                                            const ldpc_encoder::configuration& cfg)
{
  m_input_dv.resize(0);
  m_input_dv.append_bits(input);
  encode_core_region(cfg, m_input_dv);
  return *this;
}

unsigned ldpc_encoder_packed_impl::get_codeblock_length() const
{
  const unsigned base_graph_cols =
      (base_graph == ocudu::ldpc_base_graph_type::BG1) ? (ocudu::ldpc::BG1_N_FULL) : (ocudu::ldpc::BG2_N_FULL);
  return (base_graph_cols - ocudu::ldpc::bg_punctured_nodes) * lifting_size;
}

void ldpc_encoder_packed_impl::write_codeblock(span<uint8_t> data, unsigned offset) const
{
  aux.zero(data.size());
  bool ok = write_codeblock(aux, offset, data.size());
  ocudu_assert(ok, "Packed LDPC write_codeblock path is unavailable.");
  unsigned   num_bytes = (data.size() + 7U) / 8U;
  bit_buffer packed    = bit_buffer::from_bytes({aux.data(), num_bytes}).first(data.size());
  ocuduvec::bit_unpack(data, packed);
}

void ldpc_encoder_packed_impl::convert_input_into_unaligned_blocks(const ocudu::bit_buffer& input,
                                                                   std::vector<uint64_t>&   output_blocks) const
{
  output_blocks.resize(K_base());
  const uint64_t z_mask       = mask_for_z(lifting_size);
  const uint32_t bytes_per_zc = (lifting_size + 7U) / 8U;

  ocudu::static_bit_buffer<ocudu::ldpc::MAX_LIFTING_SIZE> z_block_bits;
  for (uint32_t k = 0; k != K_base(); ++k) {
    z_block_bits.resize(0);
    input.extract_bits_to(z_block_bits, lifting_size * k, lifting_size);
    uint64_t data = 0;
    ocuduvec::copy(span<uint8_t>(reinterpret_cast<uint8_t*>(&data), bytes_per_zc),
                   span<const uint8_t>(z_block_bits.data(), bytes_per_zc));
    output_blocks[k] = data & z_mask;
  }
}

void ldpc_encoder_packed_impl::compute_core_parity_unaligned(const std::vector<uint64_t>& input_blocks,
                                                             std::vector<uint64_t>&       core_parity_blocks,
                                                             high_rate_option             high_rate_mode)
{
  unaligned_aux_blocks.resize(ocudu::ldpc::bg_hr_parity_nodes);
  core_parity_blocks.resize(ocudu::ldpc::bg_hr_parity_nodes);

  const uint64_t z_mask = mask_for_z(lifting_size);
  for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
    const auto& row = current_graph->get_adjacency_row(cn);

    uint64_t data = 0;
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = current_graph->get_lifted_node(cn, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      data ^= circshift_leq64(input_blocks[col], rotate, lifting_size, z_mask);
    }

    unaligned_aux_blocks[cn] = data & z_mask;
  }

  uint64_t parity[ocudu::ldpc::bg_hr_parity_nodes] = {};
  compute_high_rate_unaligned(high_rate_mode,
                              lifting_size,
                              z_mask,
                              unaligned_aux_blocks[0],
                              unaligned_aux_blocks[1],
                              unaligned_aux_blocks[2],
                              unaligned_aux_blocks[3],
                              parity);

  for (uint32_t i = 0; i != ocudu::ldpc::bg_hr_parity_nodes; ++i) {
    core_parity_blocks[i] = parity[i];
  }
}

void ldpc_encoder_packed_impl::encode_core_unaligned(ocudu::bit_buffer& input,
                                                     ocudu::bit_buffer& output,
                                                     high_rate_option   high_rate_mode)
{
  std::vector<uint64_t> input_blocks;
  convert_input_into_unaligned_blocks(input, input_blocks);
  compute_core_parity_unaligned(input_blocks, unaligned_core_parity_blocks, high_rate_mode);

  output.zero(input.size() + (ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes) * lifting_size);
  const uint32_t nof_punctured_bits = ocudu::ldpc::bg_punctured_nodes * lifting_size;
  append_bits_msb(output, input.data(), nof_punctured_bits, input.size() - nof_punctured_bits);

  for (uint64_t parity_word : unaligned_core_parity_blocks) {
    append_bits_msb(output, reinterpret_cast<const uint8_t*>(&parity_word), 0, lifting_size);
  }

  unaligned_core_region_blocks = std::move(input_blocks);
  unaligned_core_region_blocks.insert(
      unaligned_core_region_blocks.end(), unaligned_core_parity_blocks.begin(), unaligned_core_parity_blocks.end());
}

void ldpc_encoder_packed_impl::compute_extension_nodes_unaligned(ocudu::bit_buffer&           dest,
                                                                 uint32_t                     start_node_idx,
                                                                 uint32_t                     bit_in_first,
                                                                 uint32_t                     total_bits,
                                                                 const std::vector<uint64_t>& core_region_blocks) const
{
  const uint32_t zc         = lifting_size;
  const uint32_t node_count = (total_bits + bit_in_first + zc - 1) / zc;
  const uint64_t z_mask     = mask_for_z(lifting_size);

  uint32_t remaining = total_bits;
  uint32_t bit_off   = bit_in_first;

  for (uint32_t i = 0; i != node_count; ++i, bit_off = 0) {
    const uint32_t node_idx = start_node_idx + i;
    const uint32_t m        = ocudu::ldpc::bg_hr_parity_nodes + node_idx;
    const auto&    row      = current_graph->get_adjacency_row(m);

    uint64_t data = 0;
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      data ^= circshift_leq64(core_region_blocks[col], rotate, lifting_size, z_mask);
    }

    for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
      const uint16_t col    = static_cast<uint16_t>(K_base() + k);
      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        continue;
      }
      data ^= circshift_leq64(core_region_blocks[col], rotate, lifting_size, z_mask);
    }

    const uint64_t node_word = data & z_mask;
    uint32_t       count     = std::min(remaining, zc - bit_off);
    append_bits_msb(dest, reinterpret_cast<const uint8_t*>(&node_word), bit_off, count);
    remaining -= count;
  }
}

void ldpc_encoder_packed_impl::write_codeblock_unaligned(ocudu::bit_buffer& dest,
                                                         uint32_t           offset,
                                                         uint32_t           nof_bits) const
{
  const uint32_t core_end = get_nof_bits_core_region();

  if (offset < core_end) {
    uint32_t core_bits = std::min(nof_bits, core_end - offset);
    append_bits_msb(dest, m_core_output.data(), offset, core_bits);
    if (core_bits == nof_bits) {
      return;
    }
    offset = core_end;
    nof_bits -= core_bits;
  }

  const uint32_t zc         = lifting_size;
  const uint32_t ext_offset = offset - core_end;
  compute_extension_nodes_unaligned(dest, ext_offset / zc, ext_offset % zc, nof_bits, unaligned_core_region_blocks);
}

} // namespace ocudu::ldpc::packed
