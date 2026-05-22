// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed base declarations.

#pragma once

#include "../ldpc_graph_impl.h"
#include "ldpc_encoder_buffer_packed.h"
#include "ldpc_packed_bits.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/support/ocudu_assert.h"
#include "ocudu/phy/upper/codeblock_metadata.h"
#include <cmath>
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_rate_matcher_packed.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ocudu::ldpc::packed {
// CRTP base class for packed LDPC rate matchers.
// Shared logic for bit selection, offset calculation, and interleaving dispatch.
// Derived must provide:
//   template <unsigned Qm>
//   static inline void interleave_bytes_Qm(const ldpc_packed_bits&, uint32_t, ocudu::span<const uint8_t>,
//                                          ocudu::span<const uint32_t>, uint8_t*)
template <typename Derived>
class ldpc_rate_matcher_packed_base : public ldpc_rate_matcher_packed
{
protected:
  /// Maximum modulation order (number of bits per symbol) across all schemes.
  static constexpr uint32_t MAX_MODULATION_ORDER = 10; ///< Up to 1024-QAM

  struct InterleavingOffsets {
    uint8_t  bitOffset[MAX_MODULATION_ORDER]{};
    uint32_t byteOffset[MAX_MODULATION_ORDER]{};
  };

  static InterleavingOffsets calcOffsets(uint32_t E_Qm)
  {
    InterleavingOffsets offsets{};
    for (uint32_t i = 1; i < MAX_MODULATION_ORDER; i++) {
      offsets.bitOffset[i]  = (E_Qm * i) % 8;
      offsets.byteOffset[i] = E_Qm * i / 8;
    }
    return offsets;
  }

  static constexpr uint32_t BATCH_SIZE = 32;

  // ---- per-invocation state (set by init()) ----
  uint32_t m_E           = 0; ///< Rate matching output length
  uint8_t  m_q_m         = 0; ///< Modulation order (bits per symbol)
  uint32_t m_k0          = 0; ///< Starting position in the circular buffer
  uint32_t m_Ncb         = 0; ///< Circular buffer length
  uint32_t m_firstFiller = 0; ///< Index of first filler bit in codeblock
  uint32_t m_numFiller   = 0; ///< Number of filler bits
  static constexpr unsigned rate_matcher_max_bits = 131072;

  static_ldpc_packed_bits<rate_matcher_max_bits> m_rm_temp;
  static_ldpc_packed_bits<rate_matcher_max_bits> m_rm_output;

public:
  void rate_match(bit_buffer& output, const ldpc_encoder_buffer& input, const codeblock_metadata& cfg) override
  {
    const auto* packed_buf = static_cast<const ldpc_encoder_buffer_packed*>(&input);
    ocudu_assert(packed_buf->tag() == ldpc_encoder_buffer_packed::PACKED_TAG,
                 "packed LDPC rate matcher requires an ldpc_encoder_buffer_packed input");

    const ldpc_encoder_packed* encoder = packed_buf->get_encoder();
    static_cast<Derived&>(*this).doRateMatching(
        cfg, static_cast<unsigned>(output.size()), *encoder, m_rm_temp, m_rm_output);

    const unsigned num_bytes = static_cast<unsigned>((output.size() + 7U) / 8U);
    ocuduvec::reverse_bits_per_byte(output.get_buffer().data(), m_rm_output.getDataPtr(), num_bytes);
  }

  /// Initialise rate-matcher state from an OCUDU codeblock_metadata and output size.
  /// Called at the start of doRateMatching(), following ldpc_rate_matcher_impl::init().
  void init(const ocudu::codeblock_metadata& cfg, unsigned output_bits)
  {
    static constexpr unsigned base_info_cols[2]  = {22, 10}; // BG1, BG2
    static constexpr unsigned base_total_cols[2] = {66, 50};

    const unsigned bg  = (cfg.tb_common.base_graph == ocudu::ldpc_base_graph_type::BG1) ? 1u : 2u;
    const uint16_t Zc  = static_cast<uint16_t>(cfg.tb_common.lifting_size);
    const unsigned K   = base_info_cols[bg - 1] * Zc;
    const unsigned N   = base_total_cols[bg - 1] * Zc;

    m_E         = output_bits;
    m_q_m       = static_cast<uint8_t>(ocudu::get_bits_per_symbol(cfg.tb_common.mod));
    m_Ncb       = (cfg.tb_common.Nref > 0) ? std::min(static_cast<unsigned>(cfg.tb_common.Nref), N) : N;
    m_numFiller = cfg.cb_specific.nof_filler_bits;
    // firstFiller = K - nof_filler_bits - bg_punctured_nodes*Zc
    // (bg_punctured_nodes*Zc punctured bits are not stored)
    m_firstFiller = (K - m_numFiller) - ocudu::ldpc::bg_punctured_nodes * Zc;

    // k0 from TS 38.212 Table 5.4.2.1-2
    static constexpr unsigned k0_num_table[2][4] = {{0, 17, 33, 56}, {0, 13, 25, 43}};
    const unsigned k0_num = k0_num_table[bg - 1][cfg.tb_common.rv];
    m_k0 = static_cast<uint32_t>(
        Zc * std::floor(static_cast<double>(k0_num * m_Ncb) /
                        static_cast<double>(base_total_cols[bg - 1] * Zc)));
  }

  void doBitSelection(const ldpc_encoder_packed& encoder, ldpc_packed_bits& temp)
  {
    const uint32_t numOutputBits     = m_E;
    const uint32_t k0                = m_k0;
    const uint32_t firstFillerBitIdx = m_firstFiller;
    const uint32_t numFillerBits     = m_numFiller;
    const uint32_t filler_bit_offset = firstFillerBitIdx + numFillerBits;
    const uint32_t Ncb               = m_Ncb;
    const bool     has_filler_bits   = (numFillerBits != 0);

    temp.reset(numOutputBits);

    uint32_t start_idx = k0;
    if ((k0 < filler_bit_offset) && (k0 >= firstFillerBitIdx) && has_filler_bits) {
      start_idx = filler_bit_offset;
    }

    while (temp.getNumOfBits() < numOutputBits) {
      uint32_t num_bits_required            = numOutputBits - temp.getNumOfBits();
      uint32_t num_bits_to_attach_wo_filler = std::min(num_bits_required, Ncb - start_idx);
      uint32_t num_bits_to_attach           = num_bits_to_attach_wo_filler;
      uint32_t next_start_idx               = 0;
      if (has_filler_bits && (start_idx <= firstFillerBitIdx)) {
        num_bits_to_attach = std::min(num_bits_to_attach, firstFillerBitIdx - start_idx);
        if (firstFillerBitIdx - start_idx < num_bits_to_attach_wo_filler) {
          next_start_idx = filler_bit_offset;
        }
      }
      encoder.writeCodeblock(temp, start_idx, num_bits_to_attach);
      start_idx = next_start_idx;
    }
  }

  template <unsigned Qm>
  static void doInterleaving_Qm_impl(const ldpc_packed_bits& input, ldpc_packed_bits& output)
  {
    if constexpr (Qm == 1) {
      size_t numBytes = (input.getNumOfBits() + 7) / 8;
      output.setNumOfBits(input.getNumOfBits());
      std::copy(input.getDataPtr(), input.getDataPtr() + numBytes, output.getDataPtr());
    } else {
      uint32_t const             E_Qm    = input.getNumOfBits() / Qm;
      auto const                 offsets = calcOffsets(E_Qm);
      ocudu::span<const uint8_t>  bitOffset(offsets.bitOffset);
      ocudu::span<const uint32_t> byteOffset(offsets.byteOffset);

      uint32_t           E_Qm_batch       = (E_Qm + BATCH_SIZE - 1) / BATCH_SIZE;
      constexpr uint32_t numBytesPerBatch = Qm * BATCH_SIZE / 8;

      uint8_t* outPtr = output.getDataPtr();

      for (uint32_t j = 0; j < E_Qm_batch; j++) {
        Derived::template interleave_bytes_Qm<Qm>(input, j * BATCH_SIZE / 8, bitOffset, byteOffset, outPtr);
        outPtr += numBytesPerBatch;
      }
    }
  }

  static void doInterleaving(const ldpc_packed_bits& input, ldpc_packed_bits& output, uint8_t q_m)
  {
    switch (q_m) {
      case 1:
        doInterleaving_Qm_impl<1>(input, output);
        break;
      case 2:
        doInterleaving_Qm_impl<2>(input, output);
        break;
      case 4:
        doInterleaving_Qm_impl<4>(input, output);
        break;
      case 6:
        doInterleaving_Qm_impl<6>(input, output);
        break;
      case 8:
        doInterleaving_Qm_impl<8>(input, output);
        break;
      default:
        doInterleaving_Qm_impl<10>(input, output);
        break;
    }
    output.setNumOfBits(input.getNumOfBits());
  }
};

} // namespace ocudu::ldpc::packed
