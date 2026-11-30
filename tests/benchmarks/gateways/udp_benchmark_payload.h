// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/byte_buffer.h"
#include "ocudu/support/error_handling.h"
#include <algorithm>
#include <vector>

namespace ocudu {

constexpr unsigned udp_benchmark_header_size = 20;
constexpr uint32_t udp_benchmark_magic       = 0x55445031;

inline void udp_benchmark_write_integer(byte_buffer& pdu, unsigned offset, uint64_t value, unsigned size)
{
  for (unsigned i = 0; i != size; ++i) {
    pdu[offset + i] = value >> (8 * (size - i - 1));
  }
}

inline uint64_t udp_benchmark_read_integer(const byte_buffer& pdu, unsigned offset, unsigned size)
{
  uint64_t value = 0;
  for (unsigned i = 0; i != size; ++i) {
    value = (value << 8) | pdu[offset + i];
  }
  return value;
}

/// Returns the FNV-1a checksum of the header and payload, excluding the checksum field.
inline uint32_t udp_benchmark_checksum(const byte_buffer& pdu)
{
  uint32_t checksum = 2166136261U;
  unsigned index    = 0;
  for (auto it = pdu.begin(); it != pdu.end(); ++it) {
    if (index < 16 || index >= udp_benchmark_header_size) {
      checksum = (checksum ^ *it) * 16777619U;
    }
    ++index;
  }
  return checksum;
}

inline byte_buffer make_tx_byte_buffer(uint32_t length, uint64_t id = 0)
{
  if (length < udp_benchmark_header_size) {
    report_error("PDU length must include the {} byte benchmark header", udp_benchmark_header_size);
  }
  byte_buffer pdu;
  if (not pdu.resize(length)) {
    report_error("Could not allocate benchmark PDU");
  }
  unsigned index = udp_benchmark_header_size;
  for (auto it = pdu.begin() + udp_benchmark_header_size; it != pdu.end(); ++it) {
    *it = static_cast<uint8_t>(index++);
  }
  udp_benchmark_write_integer(pdu, 0, udp_benchmark_magic, 4);
  udp_benchmark_write_integer(pdu, 4, length, 4);
  udp_benchmark_write_integer(pdu, 8, id, 8);
  udp_benchmark_write_integer(pdu, 16, udp_benchmark_checksum(pdu), 4);
  return pdu;
}

/// Packet classifications within a completed observation window.
class udp_benchmark_payload_verifier
{
public:
  udp_benchmark_payload_verifier(uint64_t expected, unsigned length_) :
    seen(checked_expected(expected), false), length(length_)
  {
  }

  void observe(const byte_buffer& pdu)
  {
    if (pdu.length() < length) {
      ++truncated;
      return;
    }
    if (pdu.length() != length || pdu.length() < udp_benchmark_header_size ||
        udp_benchmark_read_integer(pdu, 0, 4) != udp_benchmark_magic ||
        udp_benchmark_read_integer(pdu, 4, 4) != length ||
        udp_benchmark_read_integer(pdu, 16, 4) != udp_benchmark_checksum(pdu)) {
      ++corrupted;
      return;
    }
    const uint64_t id = udp_benchmark_read_integer(pdu, 8, 8);
    if (id >= seen.size()) {
      ++corrupted;
      return;
    }
    if (seen[id]) {
      ++duplicates;
      return;
    }
    seen[id] = true;
    if (unique != 0 && id < highest_id) {
      ++out_of_order;
    }
    highest_id = std::max(highest_id, id);
    ++unique;
  }

  uint64_t missing() const { return seen.size() - unique; }

  void print() const
  {
    fmt::print("Payload: missing={} duplicated={} out-of-order={} cut-short={} corrupted={}\n",
               missing(),
               duplicates,
               out_of_order,
               truncated,
               corrupted);
  }

  uint64_t unique       = 0;
  uint64_t duplicates   = 0;
  uint64_t out_of_order = 0;
  uint64_t truncated    = 0;
  uint64_t corrupted    = 0;

private:
  static size_t checked_expected(uint64_t expected)
  {
    // Bound the bitmap to 12.5 MB before allocation.
    constexpr uint64_t max_tracked_pdus = 100'000'000;
    if (expected > max_tracked_pdus) {
      report_error("Benchmark expected PDU count {} exceeds tracking limit {}", expected, max_tracked_pdus);
    }
    return static_cast<size_t>(expected);
  }

  std::vector<bool> seen;
  unsigned          length;
  uint64_t          highest_id = 0;
};

} // namespace ocudu
