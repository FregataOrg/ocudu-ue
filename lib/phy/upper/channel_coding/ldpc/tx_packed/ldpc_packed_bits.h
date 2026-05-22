// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Packed LDPC bit buffer — \c ocudu::static_bit_buffer storage with LSB-first layout.
///
/// Kernels use \c getDataPtr() (LSB-first bit indices). OCUDU \c bit_buffer at API boundaries uses MSB-first;
/// packed encoder/rate-matcher entry points convert with \c ocudu::ocuduvec::reverse_bits_per_byte.
/// Bulk append uses \c ocudu::ocuduvec::copy_offset_lsb_or.

#pragma once

#include "ocudu/adt/lsb_bit_buffer.h"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstring>

namespace ocudu::ldpc::packed {

/// Non-owning LSB-first packed LDPC bit-buffer view.
class ldpc_packed_bits
{
public:
  ldpc_packed_bits() = default;

  uint32_t       getNumOfBits() const { return *num_bits_; }
  uint8_t*       getDataPtr() { return bytes_; }
  const uint8_t* getDataPtr() const { return bytes_; }

  void setNumOfBits(uint32_t new_num_of_bits)
  {
    assert(new_num_of_bits <= capacity_bits_);
    *num_bits_ = new_num_of_bits;
  }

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
    assert(num_bits_to_reset <= capacity_bits_);
    const uint32_t num_bytes = (num_bits_to_reset + 7U) / 8U;
    if (num_bytes > 0) {
      std::memset(bytes_, 0, num_bytes);
    }
    *num_bits_ = 0;
  }

  uint32_t inline get4BytesAligned(uint32_t byte_idx) const
  {
    uint32_t result = 0;
    std::memcpy(&result, getDataPtr() + byte_idx, sizeof(result));
    return result;
  }

  uint32_t inline get4Bytes(uint32_t byte_idx, uint8_t bit_offset) const
  {
    uint64_t value = 0;
    std::memcpy(&value, getDataPtr() + byte_idx, sizeof(value));
    return static_cast<uint32_t>(value >> bit_offset);
  }

  void attachBitsAligned(const uint8_t* data_to_attach,
                        uint32_t      num_bits_to_add,
                        uint32_t      offset_src_bit = 0,
                        uint32_t      offset_des_bit = 0)
  {
    auto v = make_view();
    v.append_bits_aligned(data_to_attach, num_bits_to_add, offset_src_bit, offset_des_bit);
    *num_bits_ = v.size();
  }

  void attachBits(const ldpc_packed_bits& data_vec)
  {
    if ((getNumOfBits() % 8 == 0) && (data_vec.getNumOfBits() % 8 == 0)) {
      attachBitsAligned(data_vec.getDataPtr(), data_vec.getNumOfBits());
      return;
    }
    attachBits(data_vec.getDataPtr(), data_vec.getNumOfBits());
  }

  void attachBits(const ldpc_packed_bits& data_vec, uint32_t num_of_bits)
  {
    attachBits(data_vec.getDataPtr(), num_of_bits);
  }

  void attachBits(const uint8_t* data_to_attach,
                  uint32_t      num_bits_to_add,
                  uint32_t      offset_src_bit = 0,
                  uint32_t      offset_des_bit = 0)
  {
    if (num_bits_to_add == 0) {
      return;
    }
    auto v = make_view();
    v.append_bits(data_to_attach, num_bits_to_add, offset_src_bit, offset_des_bit);
    *num_bits_ = v.size();
  }

  void attachBits(const ldpc_packed_bits& data_to_attach,
                  uint32_t                num_bits_to_add,
                  uint32_t                offset_src_bit = 0,
                  uint32_t                offset_des_bit = 0)
  {
    attachBits(data_to_attach.getDataPtr(), num_bits_to_add, offset_src_bit, offset_des_bit);
  }

protected:
  void bind_storage(uint8_t* bytes, uint32_t* num_bits, uint32_t capacity_bits)
  {
    bytes_         = bytes;
    num_bits_      = num_bits;
    capacity_bits_ = capacity_bits;
  }

private:
  ocudu::lsb_bit_buffer_view make_view() const { return {bytes_, *num_bits_, capacity_bits_}; }

  uint8_t*  bytes_         = nullptr;
  uint32_t* num_bits_      = nullptr;
  uint32_t  capacity_bits_ = 0;
};

/// Owning static packed LDPC bit buffer.
template <unsigned MaxBits>
class static_ldpc_packed_bits : public ldpc_packed_bits
{
public:
  static constexpr unsigned max_bits = MaxBits;

  static_ldpc_packed_bits() { bind_storage(bytes_.data(), &num_bits_, MaxBits); }

  explicit static_ldpc_packed_bits(uint32_t num_of_bits) : static_ldpc_packed_bits()
  {
    setNumOfBits(num_of_bits);
  }

private:
  std::array<uint8_t, (MaxBits + 7U) / 8U> bytes_{};
  uint32_t                                 num_bits_ = 0;
};

} // namespace ocudu::ldpc::packed
