// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed generic definitions.

#include "ldpc_encoder_packed_generic.h"
#include <algorithm>
#include <cstring>
#include <iterator>

namespace ocudu::ldpc::packed {

// ---- Methods moved from CRTP base ----

void ldpc_encoder_packed_generic::init(const ocudu::ldpc_encoder::configuration& cfg)
{
  init_typed_state(
      cfg, aux_z_blocks, core_parity_z_blocks, m_liftSizeAlignment, m_highRateOption, m_zMask, [this](uint16_t zc) {
        return classify_alignment(zc);
      });
}

GenericLiftSizeAlignment ldpc_encoder_packed_generic::classify_alignment(uint16_t zc) const
{
  return (zc % 8 == 0) ? GENERIC_ALIGNED : GENERIC_UNALIGNED;
}

// ---- Aligned-only core parity bits — uses uint64_t[6] scalar path ----
template <GenericLiftSizeAlignment mode>
void ldpc_encoder_packed_generic::get_core_parity_bits_generic(ocudu::lsb_bit_buffer_view& input)
{
  for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
    const auto& row = current_graph->get_adjacency_row(cn);

    uint64_t accum[GENERIC_Z_BLOCK_U64] = {0};
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = current_graph->get_lifted_node(cn, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, per_col_byte_offset[col], accum, m_zMask);
    }
    aux_z_blocks[cn].store(accum);
  }

  // Inner Inverse Encoding
  constexpr GenericLiftSizeAlignment inner_alignment = mode;
  switch (m_highRateOption) {
    case BG1_I6:
      high_rate<BG1_I6, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_zMask);
      break;
    case BG1_OTHER:
      high_rate<BG1_OTHER, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_zMask);
      break;
    case BG2_I3_7:
      high_rate<BG2_I3_7, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_zMask);
      break;
    case BG2_OTHER:
      high_rate<BG2_OTHER, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_zMask);
      break;
  }
}

// Helper: load uint64_t[6] from GenericZData, masked
static inline void load_masked(const GenericZData& zd, const GenericZMask& mask, uint64_t out[GENERIC_Z_BLOCK_U64])
{
  for (uint32_t i = 0; i != GENERIC_Z_BLOCK_U64; ++i) {
    out[i] = zd.m_data[i] & mask.mask[i];
  }
}

// Helper: XOR two uint64_t[6] arrays
static inline void xor6(uint64_t a[GENERIC_Z_BLOCK_U64], const uint64_t b[GENERIC_Z_BLOCK_U64])
{
  for (uint32_t i = 0; i != GENERIC_Z_BLOCK_U64; ++i) {
    a[i] ^= b[i];
  }
}

// Helper: copy uint64_t[6]
static inline void copy6(uint64_t dst[GENERIC_Z_BLOCK_U64], const uint64_t src[GENERIC_Z_BLOCK_U64])
{
  std::memcpy(dst, src, GENERIC_Z_BLOCK_U64 * sizeof(uint64_t));
}

// Helper: store uint64_t[6] to ocudu::lsb_bit_buffer_view at byte offset
static inline void store_to_data_vector(ocudu::lsb_bit_buffer_view& dv,
                                        uint32_t                    byteOffset,
                                        const uint64_t              data[GENERIC_Z_BLOCK_U64],
                                        uint32_t                    bytesPerZc)
{
  std::memcpy(dv.data() + byteOffset, data, bytesPerZc);
}

// Extracted generic aligned-path option implementations for inner inverse encoding
template <GenericLiftSizeAlignment alignment>
inline void high_rate_bg1_i6(const uint64_t              d0[GENERIC_Z_BLOCK_U64],
                             const uint64_t              d1[GENERIC_Z_BLOCK_U64],
                             const uint64_t              d2[GENERIC_Z_BLOCK_U64],
                             const uint64_t              d3[GENERIC_Z_BLOCK_U64],
                             uint16_t                    Zc,
                             uint32_t                    stride,
                             uint32_t                    base_addr,
                             ocudu::lsb_bit_buffer_view& input_stream,
                             const GenericZMask&         zMask)
{
  auto store_result = [&](uint32_t idx, const uint64_t data[GENERIC_Z_BLOCK_U64]) {
    store_to_data_vector(input_stream, base_addr + idx * stride, data, stride);
  };

  uint64_t res0[GENERIC_Z_BLOCK_U64];
  copy6(res0, d0);
  xor6(res0, d1);
  xor6(res0, d2);
  xor6(res0, d3);
  uint16_t rotation = Zc - 105 % Zc;
  GenericCircShift::circshift_aligned_twin(rotation, res0, zMask, stride);
  store_result(0, res0);

  uint64_t tmp[GENERIC_Z_BLOCK_U64];
  copy6(tmp, d0);
  xor6(tmp, res0);
  store_result(1, tmp);

  copy6(tmp, d3);
  xor6(tmp, res0);
  store_result(3, tmp);

  copy6(tmp, d2);
  xor6(tmp, res0);
  xor6(tmp, d3);
  store_result(2, tmp);
}

template <GenericLiftSizeAlignment alignment>
inline void high_rate_bg1_other(const uint64_t              d0[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d1[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d2[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d3[GENERIC_Z_BLOCK_U64],
                                uint16_t                    Zc,
                                uint32_t                    stride,
                                uint32_t                    base_addr,
                                ocudu::lsb_bit_buffer_view& input_stream,
                                const GenericZMask&         zMask)
{
  auto store_result = [&](uint32_t idx, const uint64_t data[GENERIC_Z_BLOCK_U64]) {
    store_to_data_vector(input_stream, base_addr + idx * stride, data, stride);
  };

  uint64_t d1_acc[GENERIC_Z_BLOCK_U64];
  copy6(d1_acc, d0);
  xor6(d1_acc, d1);
  xor6(d1_acc, d2);
  xor6(d1_acc, d3);
  store_result(0, d1_acc);

  uint64_t shifted[GENERIC_Z_BLOCK_U64];
  copy6(shifted, d1_acc);
  GenericCircShift::circshift_aligned_twin(1, shifted, zMask, stride);

  uint64_t tmp[GENERIC_Z_BLOCK_U64];
  copy6(tmp, d3);
  xor6(tmp, shifted);
  store_result(3, tmp);

  copy6(tmp, shifted);
  xor6(tmp, d0);
  store_result(1, tmp);

  copy6(tmp, d3);
  xor6(tmp, shifted);
  xor6(tmp, d2);
  store_result(2, tmp);
}

template <GenericLiftSizeAlignment alignment>
inline void high_rate_bg2_i3_7(const uint64_t              d0[GENERIC_Z_BLOCK_U64],
                               const uint64_t              d1[GENERIC_Z_BLOCK_U64],
                               const uint64_t              d2[GENERIC_Z_BLOCK_U64],
                               const uint64_t              d3[GENERIC_Z_BLOCK_U64],
                               uint16_t                    Zc,
                               uint32_t                    stride,
                               uint32_t                    base_addr,
                               ocudu::lsb_bit_buffer_view& input_stream,
                               const GenericZMask&         zMask)
{
  auto store_result = [&](uint32_t idx, const uint64_t data[GENERIC_Z_BLOCK_U64]) {
    store_to_data_vector(input_stream, base_addr + idx * stride, data, stride);
  };

  uint64_t res0[GENERIC_Z_BLOCK_U64];
  copy6(res0, d0);
  xor6(res0, d2);
  xor6(res0, d1);
  xor6(res0, d3);
  store_result(0, res0);

  uint64_t shifted[GENERIC_Z_BLOCK_U64];
  copy6(shifted, res0);
  GenericCircShift::circshift_aligned_twin(1, shifted, zMask, stride);

  uint64_t res1[GENERIC_Z_BLOCK_U64];
  copy6(res1, d0);
  xor6(res1, shifted);
  store_result(1, res1);

  uint64_t tmp[GENERIC_Z_BLOCK_U64];
  copy6(tmp, d1);
  xor6(tmp, res1);
  store_result(2, tmp);

  copy6(tmp, d3);
  xor6(tmp, shifted);
  store_result(3, tmp);
}

template <GenericLiftSizeAlignment alignment>
inline void high_rate_bg2_other(const uint64_t              d0[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d1[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d2[GENERIC_Z_BLOCK_U64],
                                const uint64_t              d3[GENERIC_Z_BLOCK_U64],
                                uint16_t                    Zc,
                                uint32_t                    stride,
                                uint32_t                    base_addr,
                                ocudu::lsb_bit_buffer_view& input_stream,
                                const GenericZMask&         zMask)
{
  auto store_result = [&](uint32_t idx, const uint64_t data[GENERIC_Z_BLOCK_U64]) {
    store_to_data_vector(input_stream, base_addr + idx * stride, data, stride);
  };

  uint64_t d2_acc[GENERIC_Z_BLOCK_U64];
  copy6(d2_acc, d0);
  xor6(d2_acc, d2);
  xor6(d2_acc, d1);
  xor6(d2_acc, d3);
  uint16_t rotation = Zc - 1;
  GenericCircShift::circshift_aligned_twin(rotation, d2_acc, zMask, stride);
  store_result(0, d2_acc);

  uint64_t data[GENERIC_Z_BLOCK_U64];
  copy6(data, d2_acc);
  xor6(data, d0);
  store_result(1, data);

  xor6(data, d1);
  store_result(2, data);

  copy6(data, d3);
  xor6(data, d2_acc);
  store_result(3, data);
}

template <high_rate_option option, GenericLiftSizeAlignment alignment>
void high_rate(const std::vector<GenericZData>& input_vec,
               std::vector<GenericZData>&       output,
               uint16_t                         Zc,
               uint32_t                         kbase_val,
               ocudu::lsb_bit_buffer_view&      input_stream,
               const GenericZMask&              zMask)
{
  (void)output;

  // Unaligned encoding is handled in ldpc_encoder_packed_impl.
  const uint32_t stride    = Zc / 8;
  const uint32_t base_addr = stride * kbase_val;

  uint64_t d0[GENERIC_Z_BLOCK_U64];
  uint64_t d1[GENERIC_Z_BLOCK_U64];
  uint64_t d2[GENERIC_Z_BLOCK_U64];
  uint64_t d3[GENERIC_Z_BLOCK_U64];
  load_masked(input_vec[0], zMask, d0);
  load_masked(input_vec[1], zMask, d1);
  load_masked(input_vec[2], zMask, d2);
  load_masked(input_vec[3], zMask, d3);

  if constexpr (option == BG1_I6) {
    high_rate_bg1_i6<alignment>(d0, d1, d2, d3, Zc, stride, base_addr, input_stream, zMask);
  } else if constexpr (option == BG1_OTHER) {
    high_rate_bg1_other<alignment>(d0, d1, d2, d3, Zc, stride, base_addr, input_stream, zMask);
  } else if constexpr (option == BG2_I3_7) {
    high_rate_bg2_i3_7<alignment>(d0, d1, d2, d3, Zc, stride, base_addr, input_stream, zMask);
  } else if constexpr (option == BG2_OTHER) {
    high_rate_bg2_other<alignment>(d0, d1, d2, d3, Zc, stride, base_addr, input_stream, zMask);
  }

  input_stream.resize((kbase_val + ocudu::ldpc::bg_hr_parity_nodes) * Zc);
}

// Explicit instantiations for high_rate
template void high_rate<BG1_I6, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                 std::vector<GenericZData>&,
                                                 uint16_t,
                                                 uint32_t,
                                                 ocudu::lsb_bit_buffer_view&,
                                                 const GenericZMask&);
template void high_rate<BG1_OTHER, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                    std::vector<GenericZData>&,
                                                    uint16_t,
                                                    uint32_t,
                                                    ocudu::lsb_bit_buffer_view&,
                                                    const GenericZMask&);
template void high_rate<BG2_I3_7, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                   std::vector<GenericZData>&,
                                                   uint16_t,
                                                   uint32_t,
                                                   ocudu::lsb_bit_buffer_view&,
                                                   const GenericZMask&);
template void high_rate<BG2_OTHER, GENERIC_ALIGNED>(const std::vector<GenericZData>&,
                                                    std::vector<GenericZData>&,
                                                    uint16_t,
                                                    uint32_t,
                                                    ocudu::lsb_bit_buffer_view&,
                                                    const GenericZMask&);

template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::encode_core(ocudu::lsb_bit_buffer_view& inputData, ocudu::lsb_bit_buffer_view& output)
{
  // Prepare twin-aligned data for systematic bits
  m_twin_aligned_data.resize(0);
  for (uint32_t col = 0; col != K_base(); ++col) {
    m_twin_aligned_data.append_bits_aligned(inputData.data() + per_col_byte_offset[col], lifting_size);
    m_twin_aligned_data.append_bits_aligned(inputData.data() + per_col_byte_offset[col], lifting_size);
  }

  get_core_parity_bits_generic<GENERIC_ALIGNED>(inputData);

  const auto punctured_bits = ocudu::ldpc::bg_punctured_nodes * lifting_size;
  output.resize(0);
  output.append_bits_aligned(inputData.data(), inputData.size() - punctured_bits, punctured_bits);
}

template void ldpc_encoder_packed_generic::encode_core<GENERIC_ALIGNED>(ocudu::lsb_bit_buffer_view&,
                                                                        ocudu::lsb_bit_buffer_view&);

void ldpc_encoder_packed_generic::encode_core_region(const ocudu::ldpc_encoder::configuration& cfg,
                                                     ocudu::lsb_bit_buffer_view&               input)
{
  init(cfg);
  if (m_liftSizeAlignment == GENERIC_ALIGNED) {
    encode_core<GENERIC_ALIGNED>(input, m_coreOutput);
  } else {
    encode_core_unaligned(input, m_coreOutput, m_highRateOption);
  }
}

// Compute aligned extension nodes — uses uint64_t[6] scalar path
template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::compute_extension_nodes(ocudu::lsb_bit_buffer_view& dest,
                                                          uint32_t                    startNodeIdx,
                                                          uint32_t                    bitInFirst,
                                                          uint32_t                    totalBits) const
{
  const auto zc           = lifting_size;
  const auto bytes_per_zc = zc / 8;
  const auto node_count   = (totalBits + bitInFirst + zc - 1) / zc;

  auto byte_offset = 0u;
  for (auto i = 0u; i != node_count; ++i, byte_offset += bytes_per_zc) {
    const auto  node_idx = startNodeIdx + i;
    const auto  m        = ocudu::ldpc::bg_hr_parity_nodes + node_idx;
    const auto& row      = current_graph->get_adjacency_row(m);

    uint64_t accum[GENERIC_Z_BLOCK_U64] = {0};
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, per_col_byte_offset[col], accum, m_zMask);
    }

    for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
      const auto     col    = static_cast<uint16_t>(K_base() + k);
      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        continue;
      }
      GenericCircShift::circshift_accu_aligned_twin(
          rotate, m_twin_aligned_data, per_col_byte_offset[col], accum, m_zMask);
    }

    std::memcpy(m_extensionBuf.data() + byte_offset, accum, bytes_per_zc);
  }

  dest.append_bits(m_extensionBuf.data(), totalBits, bitInFirst);
}

// Aligned write_codeblock_impl
template <GenericLiftSizeAlignment alignment>
void ldpc_encoder_packed_generic::write_codeblock_impl(ocudu::lsb_bit_buffer_view& dest,
                                                       uint32_t                    offset,
                                                       uint32_t                    nof_bits) const
{
  const auto core_end = get_nof_bits_core_region();

  if (offset < core_end) {
    auto core_bits = std::min(nof_bits, core_end - offset);
    dest.append_bits(m_coreOutput, core_bits, offset);
    if (core_bits == nof_bits) {
      return;
    }
    offset = core_end;
    nof_bits -= core_bits;
  }

  m_twin_aligned_data.resize(K_base() * lifting_size * 2);
  for (uint32_t col = K_base() - ocudu::ldpc::bg_punctured_nodes;
       col != K_base() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes;
       ++col) {
    const uint32_t core_output_byte_offset = per_col_byte_offset[col];
    m_twin_aligned_data.append_bits_aligned(m_coreOutput.data() + core_output_byte_offset, lifting_size);
    m_twin_aligned_data.append_bits_aligned(m_coreOutput.data() + core_output_byte_offset, lifting_size);
  }

  const uint32_t zc         = lifting_size;
  const uint32_t ext_offset = offset - core_end;

  compute_extension_nodes<alignment>(dest, ext_offset / zc, ext_offset % zc, nof_bits);
}

bool ldpc_encoder_packed_generic::write_codeblock(ocudu::lsb_bit_buffer_view& dest,
                                                  uint32_t                    offset,
                                                  uint32_t                    nof_bits) const
{
  if (m_liftSizeAlignment == GENERIC_ALIGNED) {
    write_codeblock_impl<GENERIC_ALIGNED>(dest, offset, nof_bits);
  } else {
    write_codeblock_unaligned(dest, offset, nof_bits);
  }

  return true;
}

template void ldpc_encoder_packed_generic::write_codeblock_impl<GENERIC_ALIGNED>(ocudu::lsb_bit_buffer_view&,
                                                                                 uint32_t,
                                                                                 uint32_t) const;

} // namespace ocudu::ldpc::packed
