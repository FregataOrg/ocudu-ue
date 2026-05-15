// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc packed bits declarations.

#pragma once
#include <cassert>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdlib.h>
#if defined(__AVX2__)
#include <immintrin.h>
#endif

namespace ldpcrt {
// Alias type for safe type-punned loads/stores — compiles to direct mov
// instructions at all optimisation levels (including -O0), unlike std::memcpy
// which becomes a real function call at -O0.
using uint64_alias __attribute__((may_alias)) = uint64_t;

class AlignedDataMemory
{
public:
  AlignedDataMemory() = default;
  ~AlignedDataMemory() { freeMemory(m_dataPtr); }

  // Copy
  AlignedDataMemory(const AlignedDataMemory& other) : m_numBytesMemory(other.getNumBytesAllocated())
  {
    if (m_numBytesMemory == 0) {
      return;
    }

    m_dataPtr = allocateAlignedMemory(m_numBytesMemory);
    std::memcpy(m_dataPtr, other.getPtr(), m_numBytesMemory);
  }

  // Move
  AlignedDataMemory& operator=(AlignedDataMemory&& other) noexcept
  {
    if (this != &other) {
      // Release currently owned memory before taking ownership from other.
      freeMemory(m_dataPtr);

      // Transfer ownership of resources from the other object
      m_numBytesMemory = other.m_numBytesMemory;
      m_dataPtr        = other.m_dataPtr;

      // Invalidate the other object
      other.m_numBytesMemory = 0;
      other.m_dataPtr        = nullptr;
    }
    return *this;
  }

  constexpr static unsigned ALIGN_NUM_BYTES{16};
  void                      increaseMemorySizeBits(uint32_t numOfBits)
  {
    const uint32_t remainingBits        = (numOfBits % 8 != 0) ? 1 : 0;
    const uint32_t numOfBytes           = numOfBits / 8 + remainingBits;
    const uint32_t rem                  = numOfBytes % ALIGN_NUM_BYTES;
    const uint32_t nextAlignedSizeBytes = (rem == 0) ? numOfBytes : (numOfBytes + (ALIGN_NUM_BYTES - rem));

    if (m_numBytesMemory >= nextAlignedSizeBytes)
      return;

    const auto newData = allocateAlignedMemory(nextAlignedSizeBytes);

    const uint32_t oldSize = m_numBytesMemory;
    m_numBytesMemory       = nextAlignedSizeBytes;
    // Set the new bytes to 0x0
    std::memset(&newData[oldSize], 0, nextAlignedSizeBytes - oldSize);

    if (m_dataPtr == nullptr) {
      m_dataPtr = newData;
      return;
    }

    std::memcpy(newData, m_dataPtr, oldSize * sizeof(uint8_t));
    freeMemory(m_dataPtr);
    m_dataPtr = newData;
  }

  uint8_t* getPtr() const { return m_dataPtr; }
  uint32_t getNumBytesAllocated() const { return m_numBytesMemory; }

private:
  uint32_t m_numBytesMemory{0};
  uint8_t* m_dataPtr{nullptr};

  static void freeMemory(uint8_t* ptr)
  {
    if (ptr == nullptr)
      return;

#ifdef _WIN32
    _aligned_free(static_cast<void*>(ptr));
#else
    free(ptr);
#endif
  }

  static uint8_t* allocateAlignedMemory(uint32_t numBytes)
  {
#ifdef _WIN32
    const auto newData = static_cast<uint8_t*>(_aligned_malloc(numBytes * sizeof(uint8_t), ALIGN_NUM_BYTES));
#else
    const auto newData = static_cast<uint8_t*>(std::aligned_alloc(ALIGN_NUM_BYTES, numBytes * sizeof(uint8_t)));
#endif

    if (newData == nullptr)
      throw std::bad_alloc();

    return newData;
  }
};

class ldpc_packed_bits
{
public:
  constexpr static unsigned NUM_BITS_DATA_ELEMENT{8};

  ldpc_packed_bits() = default;
  explicit ldpc_packed_bits(const uint8_t* data, uint32_t numBytes) : m_numOfBits(numBytes * 8)
  {
    m_data.increaseMemorySizeBits(m_numOfBits);
    std::memcpy(m_data.getPtr(), data, numBytes);
  }

  explicit ldpc_packed_bits(uint32_t numOfBits) { increaseMemorySizeBits(numOfBits); }

  auto     getNumOfBits() const { return m_numOfBits; }
  auto&    getDataVec() const { return m_data; }
  uint8_t* getDataPtr() const { return m_data.getPtr(); }

  void reserveMemory(uint32_t numBits) { increaseMemorySizeBits(numBits); }

  void setNumOfBits(uint32_t newNumOfBits)
  {
    assert(newNumOfBits <= m_data.getNumBytesAllocated() * 8);
    m_numOfBits = newNumOfBits;
  }

  // Reset the ldpc_packed_bits, zeroing the memory and setting numOfBits to zero
  void reset()
  {
    m_numOfBits = 0;
    std::memset(m_data.getPtr(), 0, m_data.getNumBytesAllocated());
  }

  // Reset the ldpc_packed_bits, partially zeroing the memory and setting numOfBits to zero
  void reset(uint32_t numBitsToZero)
  {
    m_numOfBits = 0;
    std::memset(m_data.getPtr(), 0, (numBitsToZero + 7) / 8);
  }

  // get 1 byte starting from bit offset, with decent speed
  inline uint8_t getByte(uint32_t idx, uint8_t bit_offset) const
  {
    const uint8_t* ptr = m_data.getPtr() + idx;
    // Fast path: byte-aligned, direct load
    if (bit_offset == 0)
      return ptr[0];
    // Slow path: bit-shifted
    return (ptr[0] >> bit_offset) | (ptr[1] << (8 - bit_offset));
  }

  // get a chunk of 4 bytes starting from bit offset, with decent speed
  inline uint32_t get4BytesAligned(uint32_t byte_idx) const
  {
    const uint8_t* ptr = m_data.getPtr() + byte_idx;

    // Fast path: byte-aligned, direct load
    uint32_t result;
    std::memcpy(&result, ptr, 4);
    return result;
  }

  // get a chunk of 4 bytes starting from bit offset, with decent speed
  inline uint32_t get4Bytes(uint32_t byte_idx, uint8_t bit_offset) const
  {
    uint64_t v;
    std::memcpy(&v, m_data.getPtr() + byte_idx, 8); // single 64-bit load
    return static_cast<uint32_t>(v >> bit_offset);
  }

  // Very slow function, only for development
  uint8_t getBit(uint32_t idx) const
  {
    const uint8_t  shiftNum = idx & 0x07;
    const uint32_t arrayIdx = idx >> 3;
    return (m_data.getPtr()[arrayIdx] >> shiftNum) & 0x01;
  }

  // Very slow function, only for development
  void setBit(uint32_t bitIdx, uint8_t newValue)
  {
    const uint8_t  bitIdxDest  = bitIdx & 0x07;
    const uint32_t byteIdxDest = bitIdx >> 3;
    const uint8_t  mask        = ~static_cast<uint8_t>(1U << bitIdxDest);
    m_data.getPtr()[byteIdxDest] &= mask;
    m_data.getPtr()[byteIdxDest] |= newValue << bitIdxDest;
  }

  // copy a number of bytes to the data vector at byte-aligned offset (decent speed)
  inline void copyDataSliceByteAligned(const uint8_t dataToAttach[], uint32_t numBytesToAdd, uint32_t offsetDesBytes)
  {
    std::copy(&dataToAttach[0], &dataToAttach[numBytesToAdd], &m_data.getPtr()[offsetDesBytes]);
  }

#if defined(__AVX2__)
  // Bit-align a 256-bit data slice from a source byte array using AVX2
  inline __m256i bitalign_src_data_slice(const uint8_t dataToAttach[],
                                         uint32_t      offSrcBytes,
                                         uint32_t      offSrcBits,
                                         uint32_t      offSrcBitsComp)
  {
    __m256i src_data    = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dataToAttach + offSrcBytes));
    __m256i src_data_p1 = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(dataToAttach + offSrcBytes + 1));

    __m256i shifted    = _mm256_srli_epi32(src_data, offSrcBits);
    __m256i shifted_p1 = _mm256_slli_epi32(src_data_p1, offSrcBitsComp);

    return _mm256_or_si256(shifted, shifted_p1);
  }
#endif

  inline void attachBitsAligned(const uint8_t dataToAttach[],
                                uint32_t      numBitsToAdd,
                                uint32_t      offsetSrcBit = 0,
                                uint32_t      offsetDesBit = 0)
  {
    // Copy byte-wise if src and dest are aligned
    const uint32_t possibleBytesToAdd = numBitsToAdd >> 3;
    const uint32_t endIdx             = possibleBytesToAdd + offsetSrcBit / 8;
    std::copy(
        &dataToAttach[offsetSrcBit / 8], &dataToAttach[endIdx], &m_data.getPtr()[(m_numOfBits + offsetDesBit) / 8]);
    setNumOfBits(getNumOfBits() + numBitsToAdd + offsetDesBit);
  }

  void attachBits(const ldpc_packed_bits& dataVec)
  {
    // differentiate between unaligned and aligned case
    if ((m_numOfBits % 8 == 0) && (dataVec.getNumOfBits() % 8 == 0)) {
      attachBitsAligned(dataVec.getDataVec().getPtr(), dataVec.getNumOfBits());
      return;
    }
    // fast SIMD function in case of unaligned data
    attachBits(dataVec.getDataVec().getPtr(), dataVec.m_numOfBits);
  }

  void attachBits(const ldpc_packed_bits& dataVec, uint32_t num_of_bits)
  {
    attachBits(dataVec.getDataVec().getPtr(), num_of_bits);
  }

  // Merge up to 8 bits from src into dest at arbitrary bit offsets.
  // Reads two source bytes to handle cross-byte spans.
  static inline void mergePartialByte(uint8_t*       destPtr,
                                      uint32_t       destByteIdx,
                                      uint32_t       destBitOff,
                                      const uint8_t* srcPtr,
                                      uint32_t       srcByteIdx,
                                      uint32_t       srcBitOff,
                                      uint32_t       count)
  {
    uint16_t w   = static_cast<uint16_t>(srcPtr[srcByteIdx]) | (static_cast<uint16_t>(srcPtr[srcByteIdx + 1]) << 8);
    uint8_t  val = static_cast<uint8_t>((w >> srcBitOff) & ((1u << count) - 1));
    destPtr[destByteIdx] |= static_cast<uint8_t>(val << destBitOff);
  }

  void
  attachBits(const uint8_t dataToAttach[], uint32_t numBitsToAdd, uint32_t offsetSrcBit = 0, uint32_t offsetDesBit = 0)
  {
    if (numBitsToAdd == 0)
      return;

    uint8_t* destPtr      = m_data.getPtr();
    uint32_t destStartBit = m_numOfBits + offsetDesBit;
    uint32_t srcStartBit  = offsetSrcBit;
    uint32_t bitsLeft     = numBitsToAdd;

    // 1) Finish initial dest partial byte so dest becomes byte-aligned
    if ((destStartBit & 7) != 0 && bitsLeft > 0) {
      uint32_t destBitOff = destStartBit & 7;
      uint32_t take       = std::min<uint32_t>(8 - destBitOff, bitsLeft);
      mergePartialByte(destPtr, destStartBit >> 3, destBitOff, dataToAttach, srcStartBit >> 3, srcStartBit & 7, take);
      destStartBit += take;
      srcStartBit += take;
      bitsLeft -= take;
    }

    // 2) Now dest is byte-aligned. Copy whole bytes while possible.
    if (bitsLeft >= 8) {
      if ((srcStartBit & 7) == 0) {
        // Source is also byte-aligned — bulk memcpy
        uint32_t bytes = bitsLeft >> 3;
        std::memcpy(destPtr + (destStartBit >> 3), dataToAttach + (srcStartBit >> 3), bytes);
        destStartBit += bytes * 8;
        srcStartBit += bytes * 8;
        bitsLeft -= bytes * 8;
      } else {
        // Source is bit-shifted; produce whole destination bytes by combining two source bytes
        uint32_t destByteIdx = destStartBit >> 3;
        uint32_t srcByteIdx  = srcStartBit >> 3;
        uint32_t srcBitOff   = srcStartBit & 7;

#if defined(__AVX2__)
        uint32_t srcBitOffComp = 8 - srcBitOff;
        while (bitsLeft >= 256) {
          __m256i aligned_data = bitalign_src_data_slice(dataToAttach, srcByteIdx, srcBitOff, srcBitOffComp);
          _mm256_storeu_si256(reinterpret_cast<__m256i*>(&destPtr[destByteIdx]), aligned_data);
          destByteIdx += 32;
          srcByteIdx += 32;
          bitsLeft -= 256;
        }
#endif

        // process 64 bits at a time
        while (bitsLeft >= 64) {
          auto     lo  = *reinterpret_cast<const uint64_alias*>(&dataToAttach[srcByteIdx]);
          auto     hi  = *reinterpret_cast<const uint64_alias*>(&dataToAttach[srcByteIdx + 1]);
          uint64_t out = (lo >> srcBitOff) | (hi << (8 - srcBitOff));
          *reinterpret_cast<uint64_alias*>(&destPtr[destByteIdx]) = out;
          destByteIdx += 8;
          srcByteIdx += 8;
          bitsLeft -= 64;
        }

        // process byte-by-byte
        while (bitsLeft >= 8) {
          uint8_t lo           = dataToAttach[srcByteIdx];
          uint8_t hi           = dataToAttach[srcByteIdx + 1];
          destPtr[destByteIdx] = static_cast<uint8_t>((lo >> srcBitOff) | (hi << (8 - srcBitOff)));
          destByteIdx++;
          srcByteIdx++;
          bitsLeft -= 8;
        }

        // Recover bit positions from byte counters for the tail
        destStartBit = destByteIdx * 8;
        srcStartBit  = srcByteIdx * 8 + srcBitOff;
      }
    }

    // 3) Tail partial byte (if any)
    if (bitsLeft > 0) {
      mergePartialByte(
          destPtr, destStartBit >> 3, destStartBit & 7, dataToAttach, srcStartBit >> 3, srcStartBit & 7, bitsLeft);
    }

    setNumOfBits(getNumOfBits() + numBitsToAdd + offsetDesBit);
  }

  // Fast version of attachDataVecWoMemAlloc
  // Uses SIMD operations for speed, if data is byte-unaligned
  // If data is byte-aligned, falls back to memcpy (and thus is equally fast as attachDataVecWoMemAlloc)
  void attachBits(const ldpc_packed_bits& dataToAttach,
                  uint32_t                numBitsToAdd,
                  uint32_t                offsetSrcBit = 0,
                  uint32_t                offsetDesBit = 0)
  {
    attachBits(dataToAttach.m_data.getPtr(), numBitsToAdd, offsetSrcBit, offsetDesBit);
  }

#if defined(__AVX2__)
  static constexpr auto AVX2_REGISTER_BYTES = 32;
  void                  storeSimdData256(uint32_t destByteIdx, __m256i simdData, __m256i mask, uint32_t numBytes)
  {
    alignas(32) uint8_t temp[AVX2_REGISTER_BYTES];
    _mm256_store_si256(reinterpret_cast<__m256i*>(temp), _mm256_and_si256(simdData, mask));
    std::memcpy(&m_data.getPtr()[destByteIdx], temp, numBytes);
  }

  void storeSimdData384(uint32_t destByteIdx, __m256i simdDataLow, __m256i simdDataHigh, __m128i maskHigh)
  {
    _mm256_storeu_si256(reinterpret_cast<__m256i*>(&m_data.getPtr()[destByteIdx]), simdDataLow);
    __m128i simdDataHigh128 = _mm256_castsi256_si128(simdDataHigh);
    _mm_maskstore_epi32(
        reinterpret_cast<int*>(&m_data.getPtr()[destByteIdx + AVX2_REGISTER_BYTES]), maskHigh, simdDataHigh128);
  }
#endif

private:
  AlignedDataMemory m_data;
  uint32_t          m_numOfBits{0};

  void increaseMemorySizeBits(uint32_t numBits) { m_data.increaseMemorySizeBits(numBits); }
};

} // namespace ldpcrt
