// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief Bit manipulation function declarations.

#pragma once

#include "ocudu/adt/bit_buffer.h"
#include "ocudu/adt/span.h"
#include <cstdint>

namespace ocudu {
namespace ocuduvec {

/// \brief Unpacks an unsigned integer value into bits.
///
/// The first bit in the sequence corresponds to the bit of index <tt> nof_bits - 1 </tt> of \c value. The LSB of \c
/// value is mapped to the last element in the sequence.
///
/// \param[out] bits Unpacked bits sequence.
/// \param[in] value Provides the value to unpack.
/// \param[in] nof_bits Indicates the number of bits to unpack.
/// \return A view of the remaining (behind \c nof_bits) unpacked bits of \c value.
span<uint8_t> bit_unpack(span<uint8_t> bits, unsigned value, unsigned nof_bits);

/// \brief Unpacks a bit buffer into bits.
/// \param[out] unpacked View of the unpacked bits.
/// \param[in] packed    Bit buffer to unpack.
/// \remark The number of unpacked elements must be equal to the packed number of bits.
void bit_unpack(span<uint8_t> unpacked, const bit_buffer& packed);

/// \brief Unpacks a bit buffer into bits.
/// \param[out] unpacked View of the unpacked bits.
/// \param[in]  packed   Bit buffer to unpack.
/// \param[in]  offset   Packed initial bit index.
void bit_unpack(span<uint8_t> unpacked, const bit_buffer& packed, unsigned offset);

/// \brief Packs a number of bits into an integer value.
/// \param[in,out] bits View of unpacked bits.
/// \param[in] nof_bits Indicates the number of bits.
/// \return An integer containing the packed bits.
/// \remark The number of elements in bits must be greater than or equal to \c nof_bits.
/// \remark \c nof_bits must not exceed 32 bits.
/// \remark After execution, \c bits will contain only the unused bits.
unsigned bit_pack(span<const uint8_t>& bits, unsigned nof_bits);

/// \brief Packs the input bits into an integer value.
///
/// The first bit in the sequence corresponds to the bit of index <tt> bits.size() - 1 </tt> of the returned value. The
/// last value in the sequence corresponds to LSB of the returned value.
///
/// \param[in] bits View of unpacked bits.
/// \return An integer containing the packed bits.
/// \remark The number of elements must not exceed 32 bits.
unsigned bit_pack(span<const uint8_t> bits);

/// \brief Packs a number of bits into a bit buffer.
/// \param[out] packed   Destination bit buffer.
/// \param[in]  unpacked View of unpacked bits.
/// \remark The number of unpacked elements must be equal to the maximum number of bits supported by the bit buffer.
void bit_pack(bit_buffer& packed, span<const uint8_t> unpacked);

/// \brief Packs a number of bits into a bit buffer.
/// \param[out] packed   Destination bit buffer.
/// \param[in]  offset   Packed initial bit index.
/// \param[in]  unpacked View of unpacked bits.
/// \remark The number of unpacked elements must be smaller than or equal to the maximum number of bits supported by the
/// bit buffer minus \c offset.
void bit_pack(bit_buffer& packed, unsigned offset, span<const uint8_t> unpacked);

/// \brief Copies \c output.size() bits from \c input, starting at \c startpos, into \c output.
/// \param[out] output   Destination of the copy.
/// \param[in]  input    Data source to copy.
/// \param[in]  startpos Bit position index to start the copy.
void copy_offset(bit_buffer& output, span<const uint8_t> input, unsigned startpos);

/// \brief Copies bits from one buffer to another.
///
/// Copies \c nof_bits bits from \c input, starting at \c in_offset, into \c output, starting at \c out_offset.
/// \param[out] output   Destination of the copy.
/// \param[in]  out_offset Output bit position index to start the copy.
/// \param[in]  input    Data source to copy.
/// \param[in]  in_offset Input bit position index to start the copy.
/// \param[in]  nof_bits Number of bits to copy.
void copy_offset(bit_buffer&       output,
                 unsigned          out_offset,
                 const bit_buffer& input,
                 unsigned          in_offset,
                 unsigned          nof_bits);

/// \brief Copy \c num_bits between byte buffers using LSB-first indices (overwrite semantics).
void copy_offset_lsb(span<uint8_t>       dst,
                     unsigned            dst_start_bit,
                     span<const uint8_t> src,
                     unsigned            src_start_bit,
                     unsigned            num_bits);

/// \brief Copy \c num_bits between byte buffers using LSB-first indices (OR-merge semantics).
///
/// Destination bits in range are merged with source bits via OR, matching packed LDPC append behavior.
void copy_offset_lsb_or(span<uint8_t>       dst,
                        unsigned            dst_start_bit,
                        span<const uint8_t> src,
                        unsigned            src_start_bit,
                        unsigned            num_bits);

/// \brief Extract \c count bits from \c bytes at LSB-first bit index \c start (bit 0 = LSB of byte 0).
template <typename Integer = uint8_t>
Integer extract_lsb(span<const uint8_t> bytes, unsigned start, unsigned count);

/// \brief Insert \c count LSBs of \c value at LSB-first bit index \c start.
template <typename Integer>
void insert_lsb(span<uint8_t> bytes, Integer value, unsigned start, unsigned count);

/// \brief Fast-path LSB copy when source and destination are byte-aligned.
///
/// Preconditions: \c dst_start_bit, \c src_start_bit and \c num_bits are multiples of 8.
void copy_offset_lsb_byte_aligned(span<uint8_t>       dst,
                                  unsigned            dst_start_bit,
                                  span<const uint8_t> src,
                                  unsigned            src_start_bit,
                                  unsigned            num_bits);

/// Reverses bits within each byte in place (MSB-first <-> LSB-first byte layout).
void reverse_bits_per_byte(span<uint8_t> bytes);

/// Reverses bits within each byte from \c src into \c dst (may be the same buffer).
void reverse_bits_per_byte(uint8_t* __restrict dst, const uint8_t* __restrict src, unsigned nbytes);

} // namespace ocuduvec
} // namespace ocudu
