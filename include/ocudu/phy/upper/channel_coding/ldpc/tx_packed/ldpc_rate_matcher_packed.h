// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc rate matcher packed declarations.

#pragma once
#include <cstddef>
#include <cstdint>

namespace ldpcrt {
class ldpc_encoder_packed;
class ldpc_packed_bits;
struct ldpc_rate_matcher_parameters;

// Lightweight C++17-compatible array view — similar to std::span but without C++20 requirement
template <typename T>
class array_view
{
private:
  const T*    m_data = nullptr;
  std::size_t m_size = 0;

public:
  // Default constructor
  constexpr array_view() noexcept = default;

  // Construct from array (deduces extent)
  template <std::size_t N>
  constexpr array_view(const T (&arr)[N]) noexcept : m_data(arr), m_size(N)
  {
  }

  // Construct from pointer and size
  constexpr array_view(const T* data, std::size_t size) noexcept : m_data(data), m_size(size) {}

  // Element access
  constexpr const T& operator[](std::size_t idx) const noexcept { return m_data[idx]; }

  // Size query
  constexpr std::size_t size() const noexcept { return m_size; }

  // Data pointer
  constexpr const T* data() const noexcept { return m_data; }

  // Empty check
  constexpr bool empty() const noexcept { return m_size == 0; }
};

// Abstract base class for LDPC rate matchers.
// Defines the public interface shared by all rate matcher implementations
// (e.g., AVX2 packed, generic packed).
class ldpc_rate_matcher_packed
{
public:
  virtual ~ldpc_rate_matcher_packed() = default;

  // Perform rate matching: bit selection followed by interleaving.
  virtual void doRateMatching(const ldpc_rate_matcher_parameters& rmParams,
                              const ldpc_encoder_packed&          encoder,
                              ldpc_packed_bits&                   temp,
                              ldpc_packed_bits&                   output) = 0;
};

} // namespace ldpcrt
