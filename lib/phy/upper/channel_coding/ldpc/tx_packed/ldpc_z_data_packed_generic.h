// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc z data packed generic declarations.

#pragma once
#include "ocudu/adt/lsb_bit_buffer.h"
#include <cassert>
#include <cstdint>
#include <cstring>

namespace ocudu::ldpc::packed {

constexpr std::size_t GENERIC_Z_BLOCK_U64 = 6; // 6 * 64 = 384 bits max

// Mask for valid bits in Z-sized uint64_t[6] blocks
struct GenericZMask {
  uint64_t mask[GENERIC_Z_BLOCK_U64] = {0};
  uint64_t low64                     = 0; // lowest 64 bits for unaligned (Z <= 64) path

  static GenericZMask from_z_size(uint16_t num_of_bits_z)
  {
    GenericZMask m;
    for (uint16_t i = 0; i != GENERIC_Z_BLOCK_U64; ++i) {
      uint16_t bit_start    = i * 64;
      uint16_t remaining    = (num_of_bits_z > bit_start) ? static_cast<uint16_t>(num_of_bits_z - bit_start) : 0;
      uint16_t bits_in_word = (remaining >= 64) ? 64 : remaining;
      m.mask[i]             = (bits_in_word == 64) ? ~uint64_t(0) : ((uint64_t(1) << bits_in_word) - 1);
    }
    m.low64 = m.mask[0];
    return m;
  }
};

// Z-sized bit container using uint64_t[6] — portable, no SIMD
class GenericZData
{
public:
  uint16_t m_Z_numOfBits{0};
  uint64_t m_data[GENERIC_Z_BLOCK_U64] = {0};

  GenericZData() = default;

  void resize_z(uint16_t z) { m_Z_numOfBits = z; }

  GenericZData(const GenericZData&)                = default;
  GenericZData(GenericZData&&) noexcept            = default;
  GenericZData& operator=(const GenericZData&)     = default;
  GenericZData& operator=(GenericZData&&) noexcept = default;

  inline void store(const uint64_t src[GENERIC_Z_BLOCK_U64]) { std::memcpy(m_data, src, sizeof(m_data)); }

  inline void store64(uint64_t data, const GenericZMask& mask)
  {
    m_data[0] = data & mask.low64;
    for (uint16_t i = 1; i != GENERIC_Z_BLOCK_U64; ++i)
      m_data[i] = 0;
  }

  // Circular shift for Z <= 64 (scalar path)
  inline void circshift_leq64(uint16_t numBitPositions, uint64_t& data, const GenericZMask& mask) const
  {
    uint64_t dataLeft  = data << (m_Z_numOfBits - numBitPositions);
    uint64_t dataRight = data >> numBitPositions;
    data               = (dataLeft | dataRight) & mask.low64;
  }

  // Circular shift + accumulate for Z <= 64
  inline void
  circshift_accu_leq64(uint16_t numBitPositions, const GenericZData& b, uint64_t& data, const GenericZMask& mask) const
  {
    uint64_t out = b.m_data[0] & mask.low64;
    circshift_leq64(numBitPositions, out, mask);
    data ^= out;
  }
};

// Generic (non-SIMD) circular-shift operations on twin-aligned data buffers.
// Uses uint64_t[6] for Z blocks up to 384 bits.
namespace GenericCircShift {
// Shift-combine kernel for aligned Z: reads from twin-aligned byte buffer,
// produces result in uint64_t[6].
// Step 1: byte offset via pointer arithmetic (coarse shift)
// Step 2: sub-64-bit shift across 6 uint64_t (fine shift)
inline void
shift_combine_aligned(const uint8_t* data_ptr, uint16_t numBitPositions, uint64_t result[GENERIC_Z_BLOCK_U64])
{
  // Coarse shift: advance pointer by whole-32-bit words (matching AVX2 epi32 granularity)
  uint16_t       shiftAmountBytes = (numBitPositions / 32) * 4;
  const uint8_t* base             = data_ptr + shiftAmountBytes;

  // Load 6 uint64_t from the twin buffer at the coarse offset
  uint64_t lo[GENERIC_Z_BLOCK_U64];
  std::memcpy(lo, base, GENERIC_Z_BLOCK_U64 * sizeof(uint64_t));

  uint16_t shiftBitsRem = numBitPositions % 32;
  if (shiftBitsRem == 0) {
    std::memcpy(result, lo, sizeof(lo));
    return;
  }

  // Load the next 32-bit-shifted block for fine bit-shift combining
  uint64_t hi[GENERIC_Z_BLOCK_U64];
  std::memcpy(hi, base + 4, GENERIC_Z_BLOCK_U64 * sizeof(uint64_t));

  // Perform epi32-style shift: operate on 32-bit halves independently
  // (matches the AVX2 _mm256_srli_epi32 / _mm256_slli_epi32 behavior)
  uint32_t compShift = 32 - shiftBitsRem;
  auto*    lo32      = reinterpret_cast<uint32_t*>(lo);
  auto*    hi32      = reinterpret_cast<uint32_t*>(hi);
  auto*    res32     = reinterpret_cast<uint32_t*>(result);
  for (uint32_t i = 0; i != GENERIC_Z_BLOCK_U64 * 2; ++i) {
    res32[i] = (lo32[i] >> shiftBitsRem) | (hi32[i] << compShift);
  }
}

// Circular shift + accumulate for aligned Z, reading from twin-aligned ocudu::lsb_bit_buffer_view
inline void circshift_accu_aligned_twin(uint16_t                          numBitPositions,
                                        const ocudu::lsb_bit_buffer_view& b,
                                        uint32_t                          byteOffset,
                                        uint64_t                          x[GENERIC_Z_BLOCK_U64],
                                        const GenericZMask&               mask)
{
  uint64_t shifted[GENERIC_Z_BLOCK_U64];
  shift_combine_aligned(b.data() + byteOffset * 2, numBitPositions, shifted);
  for (uint32_t i = 0; i != GENERIC_Z_BLOCK_U64; ++i)
    x[i] = (x[i] ^ shifted[i]) & mask.mask[i];
}

// Pure circular shift for aligned Z, using local twin-aligned temp buffer
inline void circshift_aligned_twin(uint16_t            numBitPositions,
                                   uint64_t            x[GENERIC_Z_BLOCK_U64],
                                   const GenericZMask& mask,
                                   uint32_t            liftSizeBytes)
{
  // Build twin-aligned temp: [data | data] at byte offset = liftSizeBytes
  alignas(16) uint8_t temp[96 * 2]; // MAX_LIFTING_SIZE_BYTES * 2 = 48*2 = 96
  std::memcpy(temp, x, liftSizeBytes);
  std::memcpy(temp + liftSizeBytes, x, liftSizeBytes);

  uint64_t result[GENERIC_Z_BLOCK_U64];
  shift_combine_aligned(temp, numBitPositions, result);
  for (uint32_t i = 0; i != GENERIC_Z_BLOCK_U64; ++i)
    x[i] = result[i] & mask.mask[i];
}

} // namespace GenericCircShift

} // namespace ocudu::ldpc::packed
