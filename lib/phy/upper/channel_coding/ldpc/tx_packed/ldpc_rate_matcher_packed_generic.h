// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed generic declarations.

#pragma once
#include "ldpc_rate_matcher_packed_base.h"
#include <array>

namespace ocudu::ldpc::packed {
class ldpc_rate_matcher_packed_generic : public ldpc_rate_matcher_packed_base<ldpc_rate_matcher_packed_generic>
{
public:
  ldpc_rate_matcher_packed_generic() = default;

  void doRateMatching(const ocudu::codeblock_metadata& cfg,
                      unsigned                         output_bits,
                      const ldpc_encoder_packed&       encoder,
                      ldpc_packed_bits&                temp,
                      ldpc_packed_bits&                output) override;

private:
  friend class ldpc_rate_matcher_packed_base<ldpc_rate_matcher_packed_generic>;

  // 4 x uint64_t = 256 bits, equivalent to one __m256i register
  using u64x4 = std::array<uint64_t, 4>;

  static inline u64x4 or_u64x4(const u64x4& a, const u64x4& b)
  {
    return {a[0] | b[0], a[1] | b[1], a[2] | b[2], a[3] | b[3]};
  }

  // Interleave segment 0: extract bit 0 from each byte of 32-bit input, per-lane
  static inline u64x4 interleave_segment_0(const ldpc_packed_bits& input,
                                           uint32_t                byteOffsetAll,
                                           const uint8_t           bitOffset  = 0,
                                           const uint32_t          byteOffset = 0);

  // Interleave segment n: extract bit (lane-index) from each byte, shift left by seg
  static inline u64x4 interleave_segment_n(const ldpc_packed_bits& input,
                                           uint32_t                byteOffsetAll,
                                           const uint8_t           bitOffset,
                                           const uint32_t          byteOffset,
                                           int8_t                  seg);

  // Byte-level transpose of the 8x4 lane layout to 4x8 output layout
  static inline u64x4 shuffle_8x32(const u64x4& vec);

  // Packing helpers: pack Qm-bit symbols from bytes into a compact bitstream
  template <unsigned Qm>
  static inline void pack_generic(const u64x4& v, uint8_t* output);

  static inline void pack_generic_10(const u64x4& v0, const u64x4& v1, uint8_t output[40]);

  template <unsigned Qm>
  static inline void interleave_bytes_Qm(const ldpc_packed_bits&    input,
                                         uint32_t                   byteOffsetAll,
                                         ocudu::span<const uint8_t>  bitOffset,
                                         ocudu::span<const uint32_t> byteOffset,
                                         uint8_t*                   output);
};

} // namespace ocudu::ldpc::packed
