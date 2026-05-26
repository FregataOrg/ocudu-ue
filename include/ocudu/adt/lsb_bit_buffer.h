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
#include "ocudu/support/ocudu_assert.h"
#include <array>
#include <cstdint>
#include <cstring>

namespace ocudu {

/// Non-owning LSB-first read/write view over bytes that back a bit buffer.
class lsb_bit_buffer_view
{
public:
  lsb_bit_buffer_view() = default;
  lsb_bit_buffer_view(uint8_t* bytes, uint32_t* num_bits, uint32_t capacity_bits) :
    bytes_(bytes), num_bits_(num_bits), capacity_bits_(capacity_bits)
  {
  }

  uint32_t size() const { return *num_bits_; }
  void     set_size(uint32_t n)
  {
    ocudu_assert(n <= capacity_bits_, "LSB view size {} exceeds capacity {}", n, capacity_bits_);
    *num_bits_ = n;
  }

  uint8_t*       data() { return bytes_; }
  const uint8_t* data() const { return bytes_; }

  void reset()
  {
    const uint32_t num_bytes = (capacity_bits_ + 7U) / 8U;
    if (num_bytes > 0) {
      std::memset(bytes_, 0, num_bytes);
    }
    *num_bits_ = 0;
  }

  void reset(uint32_t num_bits_to_reset)
  {
    ocudu_assert(num_bits_to_reset <= capacity_bits_,
                 "LSB view reset size {} exceeds capacity {}",
                 num_bits_to_reset,
                 capacity_bits_);
    const uint32_t num_bytes = (num_bits_to_reset + 7U) / 8U;
    if (num_bytes > 0) {
      std::memset(bytes_, 0, num_bytes);
    }
    *num_bits_ = 0;
  }

  /// Appends \c num_bits from \c src using LSB-first indices.
  void append_bits(const uint8_t* src, uint32_t num_bits, uint32_t src_bit_off = 0, uint32_t dest_bit_off = 0)
  {
    if (num_bits == 0) {
      return;
    }
    const uint32_t src_bytes = (num_bits + src_bit_off + 7U) / 8U + 1U;
    ocuduvec::copy_offset_lsb_or(bytes_span(), size() + dest_bit_off, {src, src_bytes}, src_bit_off, num_bits);
    set_size(size() + num_bits + dest_bit_off);
  }

  /// Fast-path append for byte-aligned source offset and bit count.
  void append_bits_aligned(const uint8_t* src, uint32_t num_bits, uint32_t src_bit_off = 0)
  {
    ocudu_assert((size() % 8U) == 0, "Destination start bit must be byte-aligned");
    ocudu_assert((src_bit_off % 8U) == 0, "Source start bit must be byte-aligned");
    ocudu_assert((num_bits % 8U) == 0, "Number of bits must be byte-aligned");
    ocuduvec::copy_offset_lsb_byte_aligned(
      bytes_span(), size(), {src, (num_bits + src_bit_off) / 8U}, src_bit_off, num_bits);
    set_size(size() + num_bits);
  }

  void append_bits(const lsb_bit_buffer_view& src)
  {
    if ((size() % 8U == 0U) && (src.size() % 8U == 0U)) {
      append_bits_aligned(src.data(), src.size());
      return;
    }
    append_bits(src.data(), src.size());
  }

  void append_bits(const lsb_bit_buffer_view& src, uint32_t num_bits_to_add)
  {
    append_bits(src.data(), num_bits_to_add);
  }

  void append_bits(const lsb_bit_buffer_view& src,
                   uint32_t                   num_bits_to_add,
                   uint32_t                   src_bit_off,
                   uint32_t                   dest_bit_off)
  {
    append_bits(src.data(), num_bits_to_add, src_bit_off, dest_bit_off);
  }

protected:
  void bind_storage(uint8_t* bytes, uint32_t* num_bits, uint32_t capacity_bits)
  {
    bytes_         = bytes;
    num_bits_      = num_bits;
    capacity_bits_ = capacity_bits;
  }

private:
  span<uint8_t> bytes_span() const { return {bytes_, (capacity_bits_ + 7U) / 8U}; }

  uint8_t* bytes_         = nullptr;
  uint32_t* num_bits_      = nullptr;
  uint32_t capacity_bits_ = 0;
};

/// Owning static LSB-first bit buffer.
template <unsigned MaxBits>
class lsb_static_bit_buffer : public lsb_bit_buffer_view
{
public:
  static constexpr unsigned max_bits = MaxBits;

  lsb_static_bit_buffer() { bind_storage(bytes_.data(), &num_bits_, MaxBits); }

  explicit lsb_static_bit_buffer(unsigned num_bits) : lsb_static_bit_buffer() { set_size(num_bits); }

  uint32_t get_num_bits() const { return size(); }
  void     set_num_bits(uint32_t n) { set_size(n); }

  uint8_t*       get_data_ptr() { return data(); }
  const uint8_t* get_data_ptr() const { return data(); }

private:
  std::array<uint8_t, (MaxBits + 7U) / 8U> bytes_{};
  uint32_t                                 num_bits_ = 0;
};

} // namespace ocudu