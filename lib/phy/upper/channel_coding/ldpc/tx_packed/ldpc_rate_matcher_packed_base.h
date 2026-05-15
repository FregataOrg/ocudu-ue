// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed base declarations.

#pragma once

#include "ldpc_packed_bits.h"
#include "ldpc_parameters.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_encoder_packed.h"
#include "ocudu/phy/upper/channel_coding/ldpc/tx_packed/ldpc_rate_matcher_packed.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace ldpcrt {
// CRTP base class for packed LDPC rate matchers.
// Shared logic for bit selection, offset calculation, and interleaving dispatch.
// Derived must provide:
//   template <unsigned Qm>
//   static inline void interleave_bytes_Qm(const ldpc_packed_bits&, uint32_t, array_view<const uint8_t>,
//                                          array_view<const uint32_t>, uint8_t*)
template <typename Derived>
class ldpc_rate_matcher_packed_base : public ldpc_rate_matcher_packed
{
protected:
  struct InterleavingOffsets {
    uint8_t  bitOffset[ldpc_parameters::MAX_MODULATION_ORDER]{};
    uint32_t byteOffset[ldpc_parameters::MAX_MODULATION_ORDER]{};
  };

  static InterleavingOffsets calcOffsets(uint32_t E_Qm)
  {
    InterleavingOffsets offsets{};
    for (uint32_t i = 1; i < ldpc_parameters::MAX_MODULATION_ORDER; i++) {
      offsets.bitOffset[i]  = (E_Qm * i) % 8;
      offsets.byteOffset[i] = E_Qm * i / 8;
    }
    return offsets;
  }

  static constexpr uint32_t BATCH_SIZE = 32;

  static void doBitSelection(const ldpc_rate_matcher_parameters& rmParams,
                             const ldpc_encoder_packed&          encoder,
                             ldpc_packed_bits&                   temp)
  {
    const uint32_t numOutputBits = rmParams.m_E_rateMatchOutputLength;
    temp.reset(numOutputBits);

    const uint32_t k0                = rmParams.m_k0;
    const uint32_t firstFillerBitIdx = rmParams.m_firstCodFillerBitIdx;
    const uint32_t numFillerBits     = rmParams.m_numFillerBits;
    const uint32_t filler_bit_offset = firstFillerBitIdx + numFillerBits;
    const uint32_t Ncb               = rmParams.m_Ncb;
    const bool     has_filler_bits   = (numFillerBits != 0);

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
      array_view<const uint8_t>  bitOffset(offsets.bitOffset);
      array_view<const uint32_t> byteOffset(offsets.byteOffset);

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

  friend struct Ldpcrt_RateMatcher_BitSelection_Test;
};

} // namespace ldpcrt
