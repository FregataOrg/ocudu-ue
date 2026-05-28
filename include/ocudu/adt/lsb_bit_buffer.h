// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief LSB-first bit-buffer utilities for non-owning views and static storage.
///
/// OCUDU bit buffers are generally consumed as MSB-first at API boundaries. Some high-performance kernels,
/// such as packed LDPC implementations, benefit from LSB-first indexing where bit 0 is the LSB of byte 0.
/// This header provides reusable, bounds-aware LSB-first helpers without exposing codec-specific details.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/support/ocudu_assert.h"
#include <array>
#include <cstdint>
#include <cstring>

namespace ocudu {

/// Non-owning LSB-first read/write view over bytes backing a bit buffer.
///
/// Mirrors the \c bit_buffer / \c bit_buffer_base split: owning subclasses call
/// \c set_buffer() to register their storage, and size lives as a plain value
/// (\c current_size_) in this base.  Internal word type, bit-width constant, and
/// word-count helpers follow the same pattern as \c detail::bit_buffer_base.
class lsb_bit_buffer_view
{
protected:
  /// Internal storage word — one byte, matching \c bit_buffer::word_t.
  using word_t = uint8_t;

  /// Number of bits in one storage word.
  static constexpr unsigned bits_per_word = sizeof(word_t) * 8U;

  /// Returns the number of words required to hold \c nof_bits bits.
  static constexpr unsigned calculate_nof_words(unsigned nof_bits)
  {
    return (nof_bits + (bits_per_word - 1U)) / bits_per_word;
  }

  /// Returns the number of words currently used (may include a partial tail word).
  unsigned nof_words() const { return calculate_nof_words(current_size); }

  /// Default constructor — leaves the view unbound.  Only for subclass use.
  lsb_bit_buffer_view() = default;

  /// Registers backing storage.  Called by owning subclasses.
  void set_buffer(word_t* buf, unsigned capacity, unsigned sz = 0)
  {
    buffer        = buf;
    capacity_bits = capacity;
    current_size  = sz;
  }

public:
  lsb_bit_buffer_view(const lsb_bit_buffer_view&)            = default;
  lsb_bit_buffer_view& operator=(const lsb_bit_buffer_view&) = default;
  lsb_bit_buffer_view(lsb_bit_buffer_view&&)                 = default;
  lsb_bit_buffer_view& operator=(lsb_bit_buffer_view&&)      = default;
  ~lsb_bit_buffer_view()                                     = default;

  /// Gets the current bit count.
  unsigned size() const { return current_size; }

  /// Returns true if the buffer holds no bits.
  bool is_empty() const { return current_size == 0; }

  /// Resizes to \c nof_bits bits.  Asserts \c nof_bits does not exceed the capacity.
  void resize(unsigned nof_bits)
  {
    ocudu_assert(nof_bits <= capacity_bits, "LSB view size {} exceeds capacity {}", nof_bits, capacity_bits);
    current_size = nof_bits;
  }

  word_t*       data() { return buffer; }
  const word_t* data() const { return buffer; }

  /// Gets the currently used storage as a writable byte span.
  span<word_t> get_buffer() { return {buffer, nof_words()}; }

  /// Gets the currently used storage as a read-only byte span.
  span<const word_t> get_buffer() const { return {buffer, nof_words()}; }

  /// Fills the current bits with zeros and resets the size to zero.
  void zero()
  {
    std::memset(buffer, 0, nof_words());
    current_size = 0;
  }

  /// Zeroes the first \c nof_bits bits and resets the size to zero.
  void zero(unsigned nof_bits)
  {
    ocudu_assert(nof_bits <= capacity_bits, "LSB view zero size {} exceeds capacity {}", nof_bits, capacity_bits);
    std::memset(buffer, 0, calculate_nof_words(nof_bits));
    current_size = 0;
  }

  /// Appends \c nof_bits bits from the raw pointer \c src using LSB-first indices.
  void append_bits(const word_t* src, unsigned nof_bits, unsigned src_bit_off = 0)
  {
    if (nof_bits == 0) {
      return;
    }
    ocudu_assert(current_size + nof_bits <= capacity_bits,
                 "Append of {} bits exceeds buffer capacity {} (current size: {})",
                 nof_bits,
                 capacity_bits,
                 current_size);
    const unsigned src_bytes = calculate_nof_words(nof_bits + src_bit_off);
    ocuduvec::copy_offset_lsb_or(get_span(), current_size, {src, src_bytes}, src_bit_off, nof_bits);
    current_size += nof_bits;
  }

  /// Fast-path append for byte-aligned source offset and bit count.
  void append_bits_aligned(const word_t* src, unsigned nof_bits, unsigned src_bit_off = 0)
  {
    ocudu_assert((current_size % bits_per_word) == 0, "Destination start bit must be byte-aligned");
    ocudu_assert((src_bit_off % bits_per_word) == 0, "Source start bit must be byte-aligned");
    ocudu_assert((nof_bits % bits_per_word) == 0, "Number of bits must be byte-aligned");
    ocudu_assert(current_size + nof_bits <= capacity_bits,
                 "Append of {} bits exceeds buffer capacity {} (current size: {})",
                 nof_bits,
                 capacity_bits,
                 current_size);
    ocudu::ocuduvec::copy(get_span().subspan(current_size / bits_per_word, nof_bits / bits_per_word),
                          span<const word_t>(src + src_bit_off / bits_per_word, nof_bits / bits_per_word));
    current_size += nof_bits;
  }

  /// Appends all bits from \c src.
  void append_bits(const lsb_bit_buffer_view& src)
  {
    if ((current_size % bits_per_word == 0U) && (src.current_size % bits_per_word == 0U)) {
      append_bits_aligned(src.buffer, src.current_size);
      return;
    }
    append_bits(src.buffer, src.current_size);
  }

  /// Appends the first \c nof_bits bits from \c src.
  void append_bits(const lsb_bit_buffer_view& src, unsigned nof_bits)
  {
    ocudu_assert(nof_bits <= src.current_size, "Requested {} bits exceeds source size {}", nof_bits, src.current_size);
    if ((current_size % bits_per_word == 0U) && (nof_bits % bits_per_word == 0U)) {
      append_bits_aligned(src.buffer, nof_bits);
      return;
    }
    append_bits(src.buffer, nof_bits);
  }

  /// Appends \c nof_bits bits from \c src starting at \c src_bit_off with an optional \c dest_bit_off gap.
  /// Appends \c nof_bits bits from \c src starting at \c src_bit_off.
  void append_bits(const lsb_bit_buffer_view& src, unsigned nof_bits, unsigned src_bit_off)
  {
    ocudu_assert(src_bit_off + nof_bits <= src.current_size,
                 "Source range [{}, {}) exceeds source size {}",
                 src_bit_off,
                 src_bit_off + nof_bits,
                 src.current_size);
    append_bits(src.buffer, nof_bits, src_bit_off);
  }

  /// Copies \\c nof_bits from this buffer starting at \\c src_bit_off into \\p dst.
  void extract_bits_to(lsb_bit_buffer_view& dst, unsigned src_bit_off, unsigned nof_bits) const
  {
    ocudu_assert(src_bit_off + nof_bits <= current_size,
                 "Source range [{}, {}) exceeds source size {}",
                 src_bit_off,
                 src_bit_off + nof_bits,
                 current_size);

    dst.zero(nof_bits);
    dst.append_bits(*this, nof_bits, src_bit_off);
  }

  /// Equal-to operator: true if both buffers hold the same number of bits with identical content.
  bool operator==(const lsb_bit_buffer_view& other) const
  {
    if (current_size != other.current_size) {
      return false;
    }
    // Compare all fully occupied words.
    const unsigned nof_full = current_size / bits_per_word;
    if (std::memcmp(buffer, other.buffer, nof_full) != 0) {
      return false;
    }
    // Compare the used LSBs of the tail word (if any).
    const unsigned remainder = current_size % bits_per_word;
    if (remainder == 0) {
      return true;
    }
    const auto mask = static_cast<word_t>((1U << remainder) - 1U);
    return (buffer[nof_full] & mask) == (other.buffer[nof_full] & mask);
  }

  /// Not-equal-to operator.
  bool operator!=(const lsb_bit_buffer_view& other) const { return !(*this == other); }

private:
  /// Returns a span over all capacity bytes — used by copy helpers that write into unused tail bytes.
  span<word_t> get_span() const { return {buffer, calculate_nof_words(capacity_bits)}; }

  word_t*  buffer        = nullptr;
  unsigned capacity_bits = 0;
  unsigned current_size  = 0;
};

/// Owning static LSB-first bit buffer with compile-time maximum capacity.
template <unsigned MaxBits>
class lsb_static_bit_buffer : public lsb_bit_buffer_view
{
public:
  static constexpr unsigned max_bits = MaxBits;

  lsb_static_bit_buffer() { set_buffer(bytes.data(), MaxBits); }

  explicit lsb_static_bit_buffer(unsigned nof_bits) : lsb_static_bit_buffer() { resize(nof_bits); }

  /// Copy is deleted: the base stores a raw pointer into this object's storage.
  lsb_static_bit_buffer(const lsb_static_bit_buffer&)            = delete;
  lsb_static_bit_buffer& operator=(const lsb_static_bit_buffer&) = delete;

  /// Move constructor: copies storage bytes, then rebinds base pointer to own array.
  lsb_static_bit_buffer(lsb_static_bit_buffer&& other) noexcept : lsb_static_bit_buffer()
  {
    bytes = other.bytes;
    resize(other.size());
  }

  /// Move assignment: copies storage bytes (base pointer already targets own array).
  lsb_static_bit_buffer& operator=(lsb_static_bit_buffer&& other) noexcept
  {
    if (this != &other) {
      bytes = other.bytes;
      resize(other.size());
    }
    return *this;
  }

  ~lsb_static_bit_buffer() = default;

private:
  std::array<word_t, calculate_nof_words(MaxBits)> bytes{};
};

} // namespace ocudu
