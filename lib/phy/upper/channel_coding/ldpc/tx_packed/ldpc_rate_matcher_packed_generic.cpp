// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed generic definitions.

#include "ldpc_rate_matcher_packed_generic.h"
#include <cstring>

namespace ocudu::ldpc::packed {

ldpc_rate_matcher_packed_generic::~ldpc_rate_matcher_packed_generic() = default;

// ---- Interleave helpers using 4 x uint64_t ----

inline ldpc_rate_matcher_packed_generic::u64x4
ldpc_rate_matcher_packed_generic::interleave_segment_0(const ocudu::lsb_bit_buffer_view& input,
                                                       uint32_t                          byte_offset_all,
                                                       const uint8_t                     bit_offset,
                                                       const uint32_t                    byte_offset)
{
  uint32_t input_segment = (bit_offset == 0 && byte_offset == 0)
                               ? extract_batch_size_bits_aligned(input, byte_offset_all)
                               : extract_batch_size_bits(input, byte_offset_all + byte_offset, bit_offset);

  // Replicate AVX2 Variant B: mask bit positions per lane and normalize to 0/1 per byte.
  // u64[k] holds lanes 2k (lo 32 bits) and 2k+1 (hi 32 bits).
  static constexpr uint32_t bit_select[8] = {
      0x01010101U, 0x02020202U, 0x04040404U, 0x08080808U, 0x10101010U, 0x20202020U, 0x40404040U, 0x80808080U};

  u64x4 result;
  for (int k = 0; k != 4; ++k) {
    uint32_t lo = ((input_segment & bit_select[2 * k]) >> (2 * k)) & 0x01010101U;
    uint32_t hi = ((input_segment & bit_select[2 * k + 1]) >> (2 * k + 1)) & 0x01010101U;
    result[k]   = static_cast<uint64_t>(hi) << 32 | lo;
  }
  return result;
}

inline ldpc_rate_matcher_packed_generic::u64x4
ldpc_rate_matcher_packed_generic::interleave_segment_n(const ocudu::lsb_bit_buffer_view& input,
                                                       uint32_t                          byte_offset_all,
                                                       const uint8_t                     bit_offset,
                                                       const uint32_t                    byte_offset,
                                                       int8_t                            seg)
{
  uint32_t                  input_segment = extract_batch_size_bits(input, byte_offset_all + byte_offset, bit_offset);
  static constexpr uint32_t bit_select[8] = {
      0x01010101U, 0x02020202U, 0x04040404U, 0x08080808U, 0x10101010U, 0x20202020U, 0x40404040U, 0x80808080U};

  u64x4 result;
  for (int k = 0; k != 4; ++k) {
    uint32_t lo = ((((input_segment & bit_select[2 * k]) >> (2 * k)) & 0x01010101U) << seg);
    uint32_t hi = ((((input_segment & bit_select[2 * k + 1]) >> (2 * k + 1)) & 0x01010101U) << seg);
    result[k]   = static_cast<uint64_t>(hi) << 32 | lo;
  }
  return result;
}

inline ldpc_rate_matcher_packed_generic::u64x4 ldpc_rate_matcher_packed_generic::shuffle_8x32(const u64x4& vec)
{
  // Combined permutation equivalent to AVX2 pshufb + permutevar8x32_epi32.
  // Transposes the 8-lane x 4-byte layout to a 4-group x 8-byte output layout.
  static constexpr uint8_t perm[32] = {0, 4, 8,  12, 16, 20, 24, 28, 1, 5, 9,  13, 17, 21, 25, 29,
                                       2, 6, 10, 14, 18, 22, 26, 30, 3, 7, 11, 15, 19, 23, 27, 31};

  const auto* src = reinterpret_cast<const uint8_t*>(vec.data());
  u64x4       result;
  auto*       dst = reinterpret_cast<uint8_t*>(result.data());
  for (int i = 0; i != 32; ++i) {
    dst[i] = src[perm[i]];
  }
  return result;
}

// Pack Qm-bit symbols (one per byte) into a compact bitstream, matching the AVX2 pack logic.
// Each 32-bit lane holds 4 bytes (4 symbols); we extract Qm bits from each and concatenate.
template <unsigned Qm>
inline void ldpc_rate_matcher_packed_generic::pack_generic(const u64x4& v, uint8_t* output)
{
  static_assert(Qm == 2 || Qm == 4 || Qm == 6, "pack_generic supports Qm = 2, 4, 6");
  constexpr uint32_t mask           = (1U << Qm) - 1;
  constexpr uint32_t bytes_per_lane = (4 * Qm) / 8; // Qm=2→1, Qm=4→2, Qm=6→3

  const auto* lanes = reinterpret_cast<const uint32_t*>(v.data());
  for (int i = 0; i != 8; ++i) {
    uint32_t lane   = lanes[i];
    uint32_t a      = lane & mask;
    uint32_t b      = ((lane >> 8) & mask) << Qm;
    uint32_t c      = ((lane >> 16) & mask) << (2 * Qm);
    uint32_t d      = ((lane >> 24) & mask) << (3 * Qm);
    uint32_t packed = a | b | c | d;
    std::memcpy(output + i * bytes_per_lane, &packed, bytes_per_lane);
  }
}

inline void ldpc_rate_matcher_packed_generic::pack_generic_10(const u64x4& v0, const u64x4& v1, uint8_t output[40])
{
  const auto* bytes0 = reinterpret_cast<const uint8_t*>(v0.data());
  const auto* bytes1 = reinterpret_cast<const uint8_t*>(v1.data());

  // 8 groups of 4 symbols, each 10 bits → 40 bits = 5 bytes per group
  for (int g = 0; g != 8; ++g) {
    uint64_t packed = 0;
    for (int s = 0; s != 4; ++s) {
      uint16_t sym = bytes0[g * 4 + s] | (static_cast<uint16_t>(bytes1[g * 4 + s]) << 8);
      sym &= 0x03ff; // 10 bits
      packed |= static_cast<uint64_t>(sym) << (10 * s);
    }
    uint8_t* dst = output + g * 5;
    std::memcpy(dst, &packed, 5);
  }
}

template <unsigned Qm>
inline void ldpc_rate_matcher_packed_generic::interleave_batch_qm(const ocudu::lsb_bit_buffer_view& input,
                                                                  uint32_t                          byte_offset_all,
                                                                  ocudu::span<const uint8_t>        bit_offset,
                                                                  ocudu::span<const uint32_t>       byte_offset,
                                                                  uint8_t*                          output)
{
  if constexpr (Qm == 10) {
    u64x4 vec = interleave_segment_0(input, byte_offset_all);
    for (uint8_t seg = 1; seg != 8; ++seg) {
      u64x4 temp = interleave_segment_n(input, byte_offset_all, bit_offset[seg], byte_offset[seg], seg);
      vec        = or_u64x4(vec, temp);
    }
    u64x4 vec2 = interleave_segment_0(input, byte_offset_all, bit_offset[8], byte_offset[8]);
    u64x4 vec3 = interleave_segment_n(input, byte_offset_all, bit_offset[9], byte_offset[9], 1);
    vec2       = or_u64x4(vec2, vec3);

    u64x4 shuffled0 = shuffle_8x32(vec);
    u64x4 shuffled1 = shuffle_8x32(vec2);
    pack_generic_10(shuffled0, shuffled1, output);
  } else {
    u64x4 vec = interleave_segment_0(input, byte_offset_all);
    for (uint8_t seg = 1; seg != Qm; ++seg) {
      u64x4 temp = interleave_segment_n(input, byte_offset_all, bit_offset[seg], byte_offset[seg], seg);
      vec        = or_u64x4(vec, temp);
    }
    u64x4 shuffled = shuffle_8x32(vec);
    if constexpr (Qm == 8) {
      std::memcpy(output, shuffled.data(), 32);
    } else if constexpr ((Qm == 6) || (Qm == 4) || (Qm == 2)) {
      pack_generic<Qm>(shuffled, output);
    }
  }
}

template void ldpc_rate_matcher_packed_generic::interleave_batch_qm<2>(const ocudu::lsb_bit_buffer_view&,
                                                                       uint32_t,
                                                                       ocudu::span<const uint8_t>,
                                                                       ocudu::span<const uint32_t>,
                                                                       uint8_t*);
template void ldpc_rate_matcher_packed_generic::interleave_batch_qm<4>(const ocudu::lsb_bit_buffer_view&,
                                                                       uint32_t,
                                                                       ocudu::span<const uint8_t>,
                                                                       ocudu::span<const uint32_t>,
                                                                       uint8_t*);
template void ldpc_rate_matcher_packed_generic::interleave_batch_qm<6>(const ocudu::lsb_bit_buffer_view&,
                                                                       uint32_t,
                                                                       ocudu::span<const uint8_t>,
                                                                       ocudu::span<const uint32_t>,
                                                                       uint8_t*);
template void ldpc_rate_matcher_packed_generic::interleave_batch_qm<8>(const ocudu::lsb_bit_buffer_view&,
                                                                       uint32_t,
                                                                       ocudu::span<const uint8_t>,
                                                                       ocudu::span<const uint32_t>,
                                                                       uint8_t*);
template void ldpc_rate_matcher_packed_generic::interleave_batch_qm<10>(const ocudu::lsb_bit_buffer_view&,
                                                                        uint32_t,
                                                                        ocudu::span<const uint8_t>,
                                                                        ocudu::span<const uint32_t>,
                                                                        uint8_t*);

} // namespace ocudu::ldpc::packed
