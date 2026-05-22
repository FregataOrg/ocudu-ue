// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

/// \file
/// \brief LSB-first bit-buffer utilities on top of \c ocudu::static_bit_buffer storage.
///
/// OCUDU bit buffers are generally consumed as MSB-first at API boundaries. Some high-performance kernels,
/// such as packed LDPC implementations, benefit from LSB-first indexing where bit 0 is the LSB of byte 0.
/// This header provides reusable, bounds-aware LSB-first helpers without exposing codec-specific details.

#pragma once

#include "ocudu/adt/bit_buffer.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/support/ocudu_assert.h"
#include <cstdint>
#include <cstring>

namespace ocudu {

/// Non-owning LSB-first read/write view over bytes that back a bit buffer.
class lsb_bit_buffer_view
{
public:
  lsb_bit_buffer_view() = default;
  lsb_bit_buffer_view(uint8_t* bytes, uint32_t num_bits, uint32_t capacity_bits) :
    bytes_(bytes), num_bits_(num_bits), capacity_bits_(capacity_bits)
  {
  }

  uint32_t size() const { return num_bits_; }
  void     set_size(uint32_t n) { num_bits_ = n; }

  const uint8_t* data() const { return bytes_; }

  /// Appends \c num_bits from \c src using LSB-first indices.
  void append_bits(const uint8_t* src, uint32_t num_bits, uint32_t src_bit_off = 0, uint32_t dest_bit_off = 0)
  {
    if (num_bits == 0) {
      return;
    }
    const uint32_t src_bytes = (num_bits + src_bit_off + 7U) / 8U + 1U;
    ocuduvec::copy_offset_lsb_or(bytes_span(), num_bits_ + dest_bit_off, {src, src_bytes}, src_bit_off, num_bits);
    num_bits_ += num_bits + dest_bit_off;
  }

  /// Fast-path append for byte-aligned source/destination offsets and bit count.
  void append_bits_aligned(const uint8_t* src, uint32_t num_bits, uint32_t src_bit_off = 0, uint32_t dest_bit_off = 0)
  {
    const uint32_t dest_start = num_bits_ + dest_bit_off;
    ocudu_assert((dest_start % 8U) == 0, "Destination start bit must be byte-aligned");
    ocudu_assert((src_bit_off % 8U) == 0, "Source start bit must be byte-aligned");
    ocudu_assert((num_bits % 8U) == 0, "Number of bits must be byte-aligned");
    ocuduvec::copy_offset_lsb_byte_aligned(
      bytes_span(), dest_start, {src, (num_bits + src_bit_off) / 8U}, src_bit_off, num_bits);
    num_bits_ = dest_start + num_bits;
  }

private:
  span<uint8_t> bytes_span() const { return {bytes_, (capacity_bits_ + 7U) / 8U}; }

  uint8_t* bytes_         = nullptr;
  uint32_t num_bits_      = 0;
  uint32_t capacity_bits_ = 0;
};

/// Owning static LSB-first bit buffer.
template <unsigned MaxBits>
class lsb_static_bit_buffer : public static_bit_buffer<MaxBits>
{
public:
  using base_type                     = static_bit_buffer<MaxBits>;
  static constexpr unsigned max_bits = MaxBits;

  lsb_static_bit_buffer() = default;

  explicit lsb_static_bit_buffer(unsigned num_bits)
  {
    base_type::resize(num_bits);
    base_type::zero();
  }

  lsb_bit_buffer_view view() { return {base_type::get_buffer().data(), static_cast<uint32_t>(base_type::size()), max_bits}; }

  lsb_bit_buffer_view view() const
  {
    return {const_cast<uint8_t*>(base_type::get_buffer().data()), static_cast<uint32_t>(base_type::size()), max_bits};
  }

  uint32_t get_num_bits() const { return static_cast<uint32_t>(base_type::size()); }

  void set_num_bits(uint32_t n)
  {
    ocudu_assert(n <= max_bits, "LSB buffer size {} exceeds capacity {}", n, max_bits);
    base_type::resize(n);
  }

  uint8_t*       get_data_ptr() { return base_type::get_buffer().data(); }
  const uint8_t* get_data_ptr() const { return base_type::get_buffer().data(); }

  void reset()
  {
    // Clear bytes that may contain stale bits before resetting the logical size.
    const uint32_t num_bytes = (base_type::size() + 7U) / 8U;
    if (num_bytes > 0) {
      std::memset(base_type::get_buffer().data(), 0, num_bytes);
    }
    base_type::resize(0);
  }
};

} // namespace ocudu