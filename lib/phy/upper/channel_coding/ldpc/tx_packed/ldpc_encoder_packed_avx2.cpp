// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc encoder packed avx2 definitions.

#include "ldpc_encoder_packed_avx2.h"
#include <algorithm>

namespace ocudu::ldpc::packed {

using namespace z_data;
using z_data_block = z_data::ldpc_z_data;

void ldpc_encoder_packed_avx2::init(const ocudu::ldpc_encoder::configuration& cfg)
{
  init_typed_state(cfg,
                   aux_z_blocks,
                   core_parity_z_blocks,
                   m_lift_size_alignment,
                   m_high_rate_option,
                   m_z_mask,
                   [this](uint16_t zc) { return classify_alignment(zc); });
}

lift_size_alignment ldpc_encoder_packed_avx2::classify_alignment(uint16_t zc) const
{
  return (zc > 256) ? BYTE_ALIGNED_GT_256 : (zc % 8 == 0) ? BYTE_ALIGNED_LEQ_256 : UNALIGNED;
}

// ---- Byte-aligned encoding (common case) ----
template <lift_size_alignment mode>
void ldpc_encoder_packed_avx2::get_core_parity_bits_generic(ocudu::bit_buffer& input)
{
  for (uint32_t cn = 0; cn != ocudu::ldpc::bg_hr_parity_nodes; ++cn) {
    const auto& row = current_graph->get_adjacency_row(cn);

    static constexpr bool is_gt256       = (mode == BYTE_ALIGNED_GT_256);
    __m256i               data_simd_low  = _mm256_setzero_si256();
    __m256i               data_simd_high = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate      = current_graph->get_lifted_node(cn, col);
      const auto     byte_offset = per_col_byte_offset[col];
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      if constexpr (is_gt256) {
        ldpc_circ_shift::circshift_accu_gt256_twin(
            rotate, m_twin_aligned_data, byte_offset, data_simd_low, data_simd_high);
      } else {
        ldpc_circ_shift::circshift_accu_leq256_twin(rotate, m_twin_aligned_data, byte_offset, data_simd_low, m_z_mask);
      }
    }
    // store the result(s)
    if constexpr (is_gt256) {
      aux_z_blocks[cn].store_simd(data_simd_low, data_simd_high);
    } else {
      aux_z_blocks[cn].store_simd(data_simd_low);
    }
  }

  // Inner Inverse Encoding
  constexpr lift_size_alignment inner_alignment = mode;
  switch (m_high_rate_option) {
    case BG1_I6:
      high_rate<BG1_I6, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_z_mask);
      break;
    case BG1_OTHER:
      high_rate<BG1_OTHER, inner_alignment>(
          aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_z_mask);
      break;
    case BG2_I3_7:
      high_rate<BG2_I3_7, inner_alignment>(aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_z_mask);
      break;
    case BG2_OTHER:
      high_rate<BG2_OTHER, inner_alignment>(
          aux_z_blocks, core_parity_z_blocks, lifting_size, K_base(), input, m_z_mask);
      break;
  }
}

// Lightweight twin-register wrapper for 384-bit AVX2 operations (GT_256) and 256-bit (LEQ_256).
// For LEQ_256, high is zero and operations are optimized away by compiler.
namespace {
struct twin_reg {
  __m256i low, high;
};
} // namespace
// SIMD option implementations for inner inverse encoding
template <lift_size_alignment alignment>
inline void high_rate_bg1_i6(const twin_reg&    d0,
                             const twin_reg&    d1,
                             const twin_reg&    d2,
                             const twin_reg&    d3,
                             uint16_t           zc,
                             uint32_t           kbase_val,
                             uint32_t           stride,
                             uint32_t           base_addr,
                             ocudu::bit_buffer& input_stream,
                             const z_mask&      z_mask,
                             const __m128i&     store_mask)
{
  auto res0_low  = _mm256_xor_si256(d0.low, d1.low);
  res0_low       = _mm256_xor_si256(res0_low, d2.low);
  res0_low       = _mm256_xor_si256(res0_low, d3.low);
  auto res0_high = _mm256_xor_si256(d0.high, d1.high);
  res0_high      = _mm256_xor_si256(res0_high, d2.high);
  res0_high      = _mm256_xor_si256(res0_high, d3.high);

  uint16_t rotation = zc - 105 % zc;
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    ldpc_circ_shift::circshift_gt256_twin(rotation, res0_low, res0_high, store_mask, zc / 8);
    store_simd_data384(input_stream, base_addr + 0 * stride, res0_low, res0_high, store_mask);
  } else {
    ldpc_circ_shift::circshift_leq256_twin(rotation, res0_low, z_mask, zc / 8);
    store_simd_data256(input_stream, base_addr + 0 * stride, res0_low, z_mask.low, stride);
  }

  auto d1_low  = _mm256_xor_si256(res0_low, d0.low);
  auto d1_high = _mm256_xor_si256(res0_high, d0.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 1 * stride, d1_low, d1_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 1 * stride, d1_low, z_mask.low, stride);
  }

  auto d3_low  = _mm256_xor_si256(res0_low, d3.low);
  auto d3_high = _mm256_xor_si256(res0_high, d3.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 3 * stride, d3_low, d3_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 3 * stride, d3_low, z_mask.low, stride);
  }

  auto d2_low  = _mm256_xor_si256(d3_low, d2.low);
  auto d2_high = _mm256_xor_si256(d3_high, d2.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 2 * stride, d2_low, d2_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 2 * stride, d2_low, z_mask.low, stride);
  }
}

template <lift_size_alignment alignment>
inline void high_rate_bg1_other(const twin_reg&    d0,
                                const twin_reg&    d1,
                                const twin_reg&    d2,
                                const twin_reg&    d3,
                                uint16_t           zc,
                                uint32_t           kbase_val,
                                uint32_t           stride,
                                uint32_t           base_addr,
                                ocudu::bit_buffer& input_stream,
                                const z_mask&      z_mask,
                                const __m128i&     store_mask)
{
  auto d1_low  = _mm256_xor_si256(d0.low, d1.low);
  d1_low       = _mm256_xor_si256(d1_low, d2.low);
  d1_low       = _mm256_xor_si256(d1_low, d3.low);
  auto d1_high = _mm256_xor_si256(d0.high, d1.high);
  d1_high      = _mm256_xor_si256(d1_high, d2.high);
  d1_high      = _mm256_xor_si256(d1_high, d3.high);

  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 0 * stride, d1_low, d1_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 0 * stride, d1_low, z_mask.low, stride);
  }

  auto tmp_low = d1_low, tmp_high = d1_high;
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    ldpc_circ_shift::circshift_gt256_twin(1, tmp_low, tmp_high, store_mask, zc / 8);
  } else {
    ldpc_circ_shift::circshift_leq256_twin(1, tmp_low, z_mask, zc / 8);
  }

  auto d3_low  = _mm256_xor_si256(tmp_low, d3.low);
  auto d3_high = _mm256_xor_si256(tmp_high, d3.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 3 * stride, d3_low, d3_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 3 * stride, d3_low, z_mask.low, stride);
  }

  d1_low  = _mm256_xor_si256(tmp_low, d0.low);
  d1_high = _mm256_xor_si256(tmp_high, d0.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 1 * stride, d1_low, d1_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 1 * stride, d1_low, z_mask.low, stride);
  }

  auto out2_low  = _mm256_xor_si256(d3_low, d2.low);
  auto out2_high = _mm256_xor_si256(d3_high, d2.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 2 * stride, out2_low, out2_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 2 * stride, out2_low, z_mask.low, stride);
  }
}

template <lift_size_alignment alignment>
inline void high_rate_bg2_i3_7(const twin_reg&    d0,
                               const twin_reg&    d1,
                               const twin_reg&    d2,
                               const twin_reg&    d3,
                               uint16_t           zc,
                               uint32_t           kbase_val,
                               uint32_t           stride,
                               uint32_t           base_addr,
                               ocudu::bit_buffer& input_stream,
                               const z_mask&      z_mask,
                               const __m128i&     store_mask)
{
  auto res0_low  = _mm256_xor_si256(d0.low, d2.low);
  res0_low       = _mm256_xor_si256(d1.low, res0_low);
  res0_low       = _mm256_xor_si256(res0_low, d3.low);
  auto res0_high = _mm256_xor_si256(d0.high, d2.high);
  res0_high      = _mm256_xor_si256(d1.high, res0_high);
  res0_high      = _mm256_xor_si256(res0_high, d3.high);

  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 0 * stride, res0_low, res0_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 0 * stride, res0_low, z_mask.low, stride);
  }

  auto tmp_low = res0_low, tmp_high = res0_high;
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    ldpc_circ_shift::circshift_gt256_twin(1, tmp_low, tmp_high, store_mask, zc / 8);
  } else {
    ldpc_circ_shift::circshift_leq256_twin(1, tmp_low, z_mask, zc / 8);
  }

  auto res1_low  = _mm256_xor_si256(d0.low, tmp_low);
  auto res1_high = _mm256_xor_si256(d0.high, tmp_high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 1 * stride, res1_low, res1_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 1 * stride, res1_low, z_mask.low, stride);
  }

  auto d2_low  = _mm256_xor_si256(res1_low, d1.low);
  auto d2_high = _mm256_xor_si256(res1_high, d1.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 2 * stride, d2_low, d2_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 2 * stride, d2_low, z_mask.low, stride);
  }

  auto d3_low  = _mm256_xor_si256(tmp_low, d3.low);
  auto d3_high = _mm256_xor_si256(tmp_high, d3.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 3 * stride, d3_low, d3_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 3 * stride, d3_low, z_mask.low, stride);
  }
}

template <lift_size_alignment alignment>
inline void high_rate_bg2_other(const twin_reg&    d0,
                                const twin_reg&    d1,
                                const twin_reg&    d2,
                                const twin_reg&    d3,
                                uint16_t           zc,
                                uint32_t           kbase_val,
                                uint32_t           stride,
                                uint32_t           base_addr,
                                ocudu::bit_buffer& input_stream,
                                const z_mask&      z_mask,
                                const __m128i&     store_mask)
{
  uint16_t rotation = zc - 1;
  auto     d2_low   = _mm256_xor_si256(d0.low, d2.low);
  d2_low            = _mm256_xor_si256(d1.low, d2_low);
  d2_low            = _mm256_xor_si256(d2_low, d3.low);
  auto d2_high      = _mm256_xor_si256(d0.high, d2.high);
  d2_high           = _mm256_xor_si256(d1.high, d2_high);
  d2_high           = _mm256_xor_si256(d2_high, d3.high);

  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    ldpc_circ_shift::circshift_gt256_twin(rotation, d2_low, d2_high, store_mask, zc / 8);
    store_simd_data384(input_stream, base_addr + 0 * stride, d2_low, d2_high, store_mask);
  } else {
    ldpc_circ_shift::circshift_leq256_twin(rotation, d2_low, z_mask, zc / 8);
    store_simd_data256(input_stream, base_addr + 0 * stride, d2_low, z_mask.low, stride);
  }

  auto data_low  = _mm256_xor_si256(d2_low, d0.low);
  auto data_high = _mm256_xor_si256(d2_high, d0.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 1 * stride, data_low, data_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 1 * stride, data_low, z_mask.low, stride);
  }

  data_low  = _mm256_xor_si256(data_low, d1.low);
  data_high = _mm256_xor_si256(data_high, d1.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 2 * stride, data_low, data_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 2 * stride, data_low, z_mask.low, stride);
  }

  auto d3_low  = _mm256_xor_si256(d2_low, d3.low);
  auto d3_high = _mm256_xor_si256(d2_high, d3.high);
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    store_simd_data384(input_stream, base_addr + 3 * stride, d3_low, d3_high, store_mask);
  } else {
    store_simd_data256(input_stream, base_addr + 3 * stride, d3_low, z_mask.low, stride);
  }
}

// Unified inner inverse encoding for aligned AVX2 paths.
// XOR logic is identical for GT_256 and LEQ_256; circshift/store differ by alignment.
template <high_rate_option option, lift_size_alignment alignment>
void high_rate(const std::vector<z_data_block>& input_vec,
               std::vector<z_data_block>&       output,
               uint16_t                         zc,
               uint32_t                         kbase_val,
               ocudu::bit_buffer&               input_stream,
               const z_mask&                    z_mask)
{
  (void)output;

  // Unaligned encoding is handled in ldpc_encoder_packed_impl.
  [[maybe_unused]] const __m128i store_mask = _mm256_castsi256_si128(z_mask.high);

  // Load data (low registers always, high registers only for GT_256)
  __m256i data0_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[0].m_data));
  __m256i data1_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[1].m_data));
  __m256i data2_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[2].m_data));
  __m256i data3_low  = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[3].m_data));
  __m256i data0_high = _mm256_setzero_si256();
  __m256i data1_high = _mm256_setzero_si256();
  __m256i data2_high = _mm256_setzero_si256();
  __m256i data3_high = _mm256_setzero_si256();
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    data0_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[0].m_data + AVX2_SIZE_BYTE));
    data1_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[1].m_data + AVX2_SIZE_BYTE));
    data2_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[2].m_data + AVX2_SIZE_BYTE));
    data3_high = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(input_vec[3].m_data + AVX2_SIZE_BYTE));
  }

  const uint32_t stride    = zc / 8;
  const uint32_t base_addr = stride * kbase_val;
  const twin_reg d0{data0_low, data0_high};
  const twin_reg d1{data1_low, data1_high};
  const twin_reg d2{data2_low, data2_high};
  const twin_reg d3{data3_low, data3_high};

  if constexpr (option == BG1_I6) {
    high_rate_bg1_i6<alignment>(d0, d1, d2, d3, zc, kbase_val, stride, base_addr, input_stream, z_mask, store_mask);
  } else if constexpr (option == BG1_OTHER) {
    high_rate_bg1_other<alignment>(d0, d1, d2, d3, zc, kbase_val, stride, base_addr, input_stream, z_mask, store_mask);
  } else if constexpr (option == BG2_I3_7) {
    high_rate_bg2_i3_7<alignment>(d0, d1, d2, d3, zc, kbase_val, stride, base_addr, input_stream, z_mask, store_mask);
  } else if constexpr (option == BG2_OTHER) {
    high_rate_bg2_other<alignment>(d0, d1, d2, d3, zc, kbase_val, stride, base_addr, input_stream, z_mask, store_mask);
  }

  input_stream.resize((kbase_val + ocudu::ldpc::bg_hr_parity_nodes) * zc);
}

template <lift_size_alignment alignment>
void ldpc_encoder_packed_avx2::encode_core(ocudu::bit_buffer& input_data, ocudu::bit_buffer& output)
{
  // Prepare twin-aligned data for systematic bits by resizing the static
  // twin buffer and copying whole bytes for each column pair.
  m_twin_aligned_data.resize(0);
  for (uint32_t col = 0; col != K_base(); ++col) {
    const uint8_t* col_src = input_data.data() + per_col_byte_offset[col];
    m_twin_aligned_data.append_bits_aligned(col_src, lifting_size);
    m_twin_aligned_data.append_bits_aligned(col_src, lifting_size);
  }

  // Calculate and append core parity bits to input_data
  if constexpr (alignment == BYTE_ALIGNED_GT_256) {
    get_core_parity_bits_generic<BYTE_ALIGNED_GT_256>(input_data);
  } else {
    get_core_parity_bits_generic<BYTE_ALIGNED_LEQ_256>(input_data);
  }

  // Build output: skip punctured prefix, copy remainder directly.
  const uint32_t punctured_bytes = ocudu::ldpc::bg_punctured_nodes * lifting_size / 8U;
  const uint32_t output_bits     = input_data.size() - ocudu::ldpc::bg_punctured_nodes * lifting_size;
  output.resize(0);
  output.append_bits_aligned(input_data.data() + punctured_bytes, output_bits);
}

// Explicit template instantiations
template void ldpc_encoder_packed_avx2::encode_core<BYTE_ALIGNED_GT_256>(ocudu::bit_buffer&, ocudu::bit_buffer&);
template void ldpc_encoder_packed_avx2::encode_core<BYTE_ALIGNED_LEQ_256>(ocudu::bit_buffer&, ocudu::bit_buffer&);

void ldpc_encoder_packed_avx2::encode_core_region(const ocudu::ldpc_encoder::configuration& cfg,
                                                  ocudu::bit_buffer&                        input)
{
  init(cfg);
  if (m_lift_size_alignment == BYTE_ALIGNED_GT_256) {
    encode_core<BYTE_ALIGNED_GT_256>(input, m_core_output);
  } else if (m_lift_size_alignment == BYTE_ALIGNED_LEQ_256) {
    encode_core<BYTE_ALIGNED_LEQ_256>(input, m_core_output);
  } else {
    encode_core_unaligned(input, m_core_output, m_high_rate_option);
  }
}

// Compute consecutive extension nodes and append to dest (SIMD paths only).
template <lift_size_alignment alignment>
void ldpc_encoder_packed_avx2::compute_extension_nodes(ocudu::bit_buffer& dest,
                                                       uint32_t           start_node_idx,
                                                       uint32_t           bit_in_first,
                                                       uint32_t           total_bits) const
{
  const auto zc           = lifting_size;
  const auto bytes_per_zc = zc / 8;
  const auto node_count   = (total_bits + bit_in_first + zc - 1) / zc;

  static constexpr bool          is_gt256   = (alignment == BYTE_ALIGNED_GT_256);
  [[maybe_unused]] const __m128i store_mask = _mm256_castsi256_si128(m_z_mask.high);

  auto byte_offset = 0u;
  for (auto i = 0u; i != node_count; ++i, byte_offset += bytes_per_zc) {
    const auto  node_idx = start_node_idx + i;
    const auto  m        = ocudu::ldpc::bg_hr_parity_nodes + node_idx;
    const auto& row      = current_graph->get_adjacency_row(m);

    __m256i data_simd_low  = _mm256_setzero_si256();
    __m256i data_simd_high = _mm256_setzero_si256();
    for (uint16_t col : row) {
      if ((col >= K_base()) || (col == ocudu::ldpc::NO_EDGE)) {
        break;
      }

      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        break;
      }

      if constexpr (is_gt256) {
        ldpc_circ_shift::circshift_accu_gt256_twin(
            rotate, m_twin_aligned_data, per_col_byte_offset[col], data_simd_low, data_simd_high);
      } else {
        ldpc_circ_shift::circshift_accu_leq256_twin(
            rotate, m_twin_aligned_data, per_col_byte_offset[col], data_simd_low, m_z_mask);
      }
    }

    for (uint32_t k = 0; k != ocudu::ldpc::bg_hr_parity_nodes; ++k) {
      const auto     col    = static_cast<uint16_t>(K_base() + k);
      const uint16_t rotate = current_graph->get_lifted_node(m, col);
      if (rotate == ocudu::ldpc::NO_EDGE) {
        continue;
      }

      if constexpr (is_gt256) {
        ldpc_circ_shift::circshift_accu_gt256_twin(
            rotate, m_twin_aligned_data, per_col_byte_offset[col], data_simd_low, data_simd_high);
      } else {
        ldpc_circ_shift::circshift_accu_leq256_twin(
            rotate, m_twin_aligned_data, per_col_byte_offset[col], data_simd_low, m_z_mask);
      }
    }
    if constexpr (is_gt256) {
      store_simd_data384(m_extension_buf, byte_offset, data_simd_low, data_simd_high, store_mask);
    } else {
      store_simd_data256(m_extension_buf, byte_offset, data_simd_low, m_z_mask.low, bytes_per_zc);
    }
  }

  dest.append_bits(m_extension_buf.data(), total_bits, bit_in_first);
}

// Template version of write_codeblock_impl dispatched by alignment (aligned paths only)
template <lift_size_alignment alignment>
void ldpc_encoder_packed_avx2::write_codeblock_impl(ocudu::bit_buffer& dest, uint32_t offset, uint32_t nof_bits) const
{
  const auto core_end = get_nof_bits_core_region();

  // 1) Copy core-region portion (if any)
  if (offset < core_end) {
    auto core_bits = std::min(nof_bits, core_end - offset);
    dest.append_bits(m_core_output, core_bits, offset);
    if (core_bits == nof_bits) {
      return;
    }
    offset = core_end;
    nof_bits -= core_bits;
  }

  // 2) Extension region: build twin-aligned buffer (systematic + parity)
  m_twin_aligned_data.resize(K_base() * lifting_size * 2);

  // Append parity columns (two copies per column) using fast aligned append
  for (uint32_t col = K_base() - ocudu::ldpc::bg_punctured_nodes;
       col != K_base() + ocudu::ldpc::bg_hr_parity_nodes - ocudu::ldpc::bg_punctured_nodes;
       ++col) {
    const uint8_t* core_src = m_core_output.data() + per_col_byte_offset[col];
    m_twin_aligned_data.append_bits_aligned(core_src, lifting_size);
    m_twin_aligned_data.append_bits_aligned(core_src, lifting_size);
  }

  const uint32_t ext_offset = offset - core_end;
  compute_extension_nodes<alignment>(dest, ext_offset / lifting_size, ext_offset % lifting_size, nof_bits);
}

bool ldpc_encoder_packed_avx2::write_codeblock(ocudu::bit_buffer& dest, uint32_t offset, uint32_t nof_bits) const
{
  if (m_lift_size_alignment == BYTE_ALIGNED_GT_256) {
    write_codeblock_impl<BYTE_ALIGNED_GT_256>(dest, offset, nof_bits);
  } else if (m_lift_size_alignment == BYTE_ALIGNED_LEQ_256) {
    write_codeblock_impl<BYTE_ALIGNED_LEQ_256>(dest, offset, nof_bits);
  } else {
    this->write_codeblock_unaligned(dest, offset, nof_bits);
  }

  return true;
}

// Explicit template instantiations for write_codeblock_impl
template void
ldpc_encoder_packed_avx2::write_codeblock_impl<BYTE_ALIGNED_GT_256>(ocudu::bit_buffer&, uint32_t, uint32_t) const;
template void
ldpc_encoder_packed_avx2::write_codeblock_impl<BYTE_ALIGNED_LEQ_256>(ocudu::bit_buffer&, uint32_t, uint32_t) const;

} // namespace ocudu::ldpc::packed
