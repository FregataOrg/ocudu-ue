// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed base declarations.
#pragma once

#include "../ldpc_graph_impl.h"
#include "../ldpc_luts_impl.h"
#include "ocudu/adt/lsb_bit_buffer.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/codeblock_metadata.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_encoder_buffer.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc_rate_matcher.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ocudu::ldpc::packed {
// CRTP base class for packed LDPC rate matchers.
// Shared logic for bit selection, offset calculation, and interleaving dispatch.
// Derived must provide:
//   template <unsigned Qm>
//   static inline void interleave_batch_qm(const ocudu::lsb_bit_buffer_view&, uint32_t, ocudu::span<const uint8_t>,
//                                          ocudu::span<const uint32_t>, uint8_t*)
template <typename Derived>
class ldpc_rate_matcher_packed_base : public ocudu::ldpc_rate_matcher
{
protected:
  /// Maximum modulation order (number of bits per symbol) across all schemes.
  static constexpr uint32_t MAX_MODULATION_ORDER = 10; ///< Up to 1024-QAM

  struct interleaving_offsets {
    uint8_t  bits[MAX_MODULATION_ORDER]{};
    uint32_t bytes[MAX_MODULATION_ORDER]{};
  };

  static interleaving_offsets calc_offsets(uint32_t E_Qm)
  {
    interleaving_offsets offsets{};
    for (uint32_t i = 1; i != MAX_MODULATION_ORDER; ++i) {
      offsets.bits[i]  = (E_Qm * i) % 8;
      offsets.bytes[i] = E_Qm * i / 8;
    }
    return offsets;
  }

  static constexpr uint32_t BATCH_SIZE = 32;

  static inline uint32_t extract_batch_size_bits_aligned(const ocudu::lsb_bit_buffer_view& input, uint32_t byte_idx)
  {
    uint32_t result = 0;
    std::memcpy(&result, input.data() + byte_idx, sizeof(result));
    return result;
  }

  static inline uint32_t extract_batch_size_bits(const ocudu::lsb_bit_buffer_view& input,
                                                 uint32_t                          byte_idx,
                                                 uint8_t                           bit_offset)
  {
    uint64_t value = 0;
    std::memcpy(&value, input.data() + byte_idx, sizeof(value));
    return static_cast<uint32_t>(value >> bit_offset);
  }

  // ---- per-invocation state (set by init()) ----
  unsigned            m_E                 = 0; ///< Rate matching output length
  unsigned            rv                  = 0; ///< Redundancy version, values in {0, 1, 2, 3}
  unsigned            modulation_order    = 1; ///< Modulation order (bits per symbol)
    ldpc_base_graph_type base_graph          = ldpc_base_graph_type::BG1; ///< Base graph
    unsigned             nof_systematic_bits = 0; ///< Number of systematic bits (including filler bits)
    unsigned             nof_filler_bits     = 0; ///< Number of filler bits
    unsigned             buffer_length       = 0; ///< Circular buffer length
    unsigned             shift_k0            = 0; ///< Shift k0 as defined in TS38.212 Table 5.4.2.1-2

    ocudu::lsb_static_bit_buffer<ldpc::MAX_CODEBLOCK_RM_SIZE> auxiliary;

  public:
    void rate_match(bit_buffer& output, const ldpc_encoder_buffer& input, const codeblock_metadata& cfg) override
    {
      rate_match_packed(cfg, static_cast<unsigned>(output.size()), input, output.get_buffer());
    }

    void rate_match_packed(const ocudu::codeblock_metadata& cfg,
                           unsigned                         output_bits,
                           const ldpc_encoder_buffer&       enc,
                           ocudu::span<uint8_t>             output)
    {
      init(cfg, output_bits);
      select_bits(enc, auxiliary);
      interleave_bits(auxiliary, output.data(), modulation_order);
      ocuduvec::reverse_bits_per_byte(output);
    }

    /// Initialise rate-matcher state from an OCUDU codeblock_metadata and output size.
    /// Called at the start of rate_match_packed(), following ldpc_rate_matcher_impl::init().
    void init(const ocudu::codeblock_metadata& cfg, unsigned output_bits)
    {
      ocudu_assert((cfg.tb_common.rv >= 0) && (cfg.tb_common.rv <= 3), "RV should an integer between 0 and 3.");

      base_graph = cfg.tb_common.base_graph;
      rv         = cfg.tb_common.rv;

      const bool     is_bg1 = (base_graph == ocudu::ldpc_base_graph_type::BG1);
      const uint16_t Zc     = static_cast<uint16_t>(cfg.tb_common.lifting_size);
      const unsigned K      = (is_bg1 ? ocudu::ldpc::BG1_N_FULL - ocudu::ldpc::BG1_M
                                      : ocudu::ldpc::BG2_N_FULL - ocudu::ldpc::BG2_M) *
                              Zc;
      const unsigned N = (is_bg1 ? ocudu::ldpc::BG1_N_SHORT : ocudu::ldpc::BG2_N_SHORT) * Zc;

      ocudu_assert(get_lifting_index(cfg.tb_common.lifting_size) != VOID_LIFTSIZE,
                   "LDPC rate matching: invalid input length.");
      ocudu_assert(output_bits <= MAX_CODEBLOCK_RM_SIZE,
                   "The length of the rate-matched codeblock is {} but it shouldn't be more than {}.",
                   output_bits,
                   MAX_CODEBLOCK_RM_SIZE);

      m_E              = output_bits;
      modulation_order = ocudu::get_bits_per_symbol(cfg.tb_common.mod);
      ocudu_assert(m_E % modulation_order == 0, "The output length should be a multiple of the modulation order.");
      buffer_length       = (cfg.tb_common.Nref > 0) ? std::min(static_cast<unsigned>(cfg.tb_common.Nref), N) : N;
      nof_systematic_bits = K - ocudu::ldpc::bg_punctured_nodes * Zc;
      ocudu_assert(cfg.cb_specific.nof_filler_bits < nof_systematic_bits,
                   "LDPC rate matching: invalid number of filler bits.");
      nof_filler_bits = cfg.cb_specific.nof_filler_bits;

      // k0 from TS 38.212 Table 5.4.2.1-2
      static constexpr std::array<double, 4> shift_factor_bg1 = {0, 17, 33, 56};
      static constexpr std::array<double, 4> shift_factor_bg2 = {0, 13, 25, 43};
      const auto&                            shift_factor      = is_bg1 ? shift_factor_bg1 : shift_factor_bg2;
      const double                           k0_num            = shift_factor[rv];
      shift_k0 = static_cast<unsigned>(Zc * std::floor(static_cast<double>(k0_num * buffer_length) /
                                                        static_cast<double>(N)));
    }

    void select_bits(const ldpc_encoder_buffer& enc, ocudu::lsb_bit_buffer_view& temp)
    {
      const uint32_t first_filler_bit  = nof_systematic_bits - nof_filler_bits;
      const uint32_t filler_bit_offset = nof_systematic_bits;
      const bool     has_filler_bits   = (nof_filler_bits != 0);

      temp.zero(m_E);

      uint32_t start_idx = shift_k0;
      if ((shift_k0 < filler_bit_offset) && (shift_k0 >= first_filler_bit) && has_filler_bits) {
        start_idx = filler_bit_offset;
      }

      while (temp.size() < m_E) {
        uint32_t num_bits_required            = m_E - temp.size();
        uint32_t num_bits_to_attach_wo_filler = std::min(num_bits_required, buffer_length - start_idx);
        uint32_t num_bits_to_attach           = num_bits_to_attach_wo_filler;
        uint32_t next_start_idx               = 0;
        if (has_filler_bits && (start_idx <= first_filler_bit)) {
          num_bits_to_attach = std::min(num_bits_to_attach, first_filler_bit - start_idx);
          if (first_filler_bit - start_idx < num_bits_to_attach_wo_filler) {
            next_start_idx = filler_bit_offset;
          }
        }
        bool wrote_packed_bits = enc.write_codeblock(temp, start_idx, num_bits_to_attach);
        ocudu_assert(wrote_packed_bits, "packed LDPC rate matcher requires an encoder exposing packed write_codeblock");
        start_idx = next_start_idx;
      }
    }

    template <unsigned Qm>
    static void interleave_bits_qm_impl(const ocudu::lsb_bit_buffer_view& input, uint8_t* output)
    {
      if constexpr (Qm == 1) {
        size_t num_bytes = (input.size() + 7) / 8;
        std::copy(input.data(), input.data() + num_bytes, output);
      } else {
        uint32_t const              e_qm       = input.size() / Qm;
        auto const                  offsets    = calc_offsets(e_qm);
        ocudu::span<const uint8_t>  bit_offset(offsets.bits);
        ocudu::span<const uint32_t> byte_offset(offsets.bytes);

        uint32_t           e_qm_batch         = (e_qm + BATCH_SIZE - 1) / BATCH_SIZE;
        constexpr uint32_t num_bytes_per_batch = Qm * BATCH_SIZE / 8;

        uint8_t*       out_ptr      = output;
        const uint32_t output_bytes = (input.size() + 7) / 8;

        for (uint32_t j = 0; j != e_qm_batch; ++j) {
          const uint32_t bytes_remaining = output_bytes - static_cast<uint32_t>(out_ptr - output);
          if (bytes_remaining >= num_bytes_per_batch) {
            Derived::template interleave_batch_qm<Qm>(input, j * BATCH_SIZE / 8, bit_offset, byte_offset, out_ptr);
            out_ptr += num_bytes_per_batch;
          } else {
            // Last partial batch: write to scratch to avoid overflowing the output buffer.
            alignas(32) uint8_t scratch[num_bytes_per_batch];
            Derived::template interleave_batch_qm<Qm>(input, j * BATCH_SIZE / 8, bit_offset, byte_offset, scratch);
            std::memcpy(out_ptr, scratch, bytes_remaining);
            out_ptr += bytes_remaining;
          }
        }
      }
    }

    static void interleave_bits(const ocudu::lsb_bit_buffer_view& input, uint8_t* output, uint8_t q_m)
    {
      switch (q_m) {
        case 1:
          interleave_bits_qm_impl<1>(input, output);
          break;
        case 2:
          interleave_bits_qm_impl<2>(input, output);
          break;
        case 4:
          interleave_bits_qm_impl<4>(input, output);
          break;
        case 6:
          interleave_bits_qm_impl<6>(input, output);
          break;
        case 8:
          interleave_bits_qm_impl<8>(input, output);
          break;
        default:
          interleave_bits_qm_impl<10>(input, output);
          break;
      }
    }
  };

  } // namespace ocudu::ldpc::packed
