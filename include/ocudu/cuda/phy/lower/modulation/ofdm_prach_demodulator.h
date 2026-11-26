// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Demodulation of the PRACH occasions of a slot on the GPU, as per TS 38.211, Section 5.3.2.
///
/// The demodulator transforms the baseband samples of a preamble, and gathers the subcarriers of
/// every frequency domain occasion into the PRACH grid.

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/cuda/adt/cuda_error.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include <array>
#include <chrono>
#include <memory>

namespace ocudu {
namespace cuda {

/// [Implementation-defined] Largest number of frequency domain occasions a demodulation covers.
static constexpr unsigned PRACH_DEMODULATOR_MAX_FD_OCCASIONS = 16;

/// Shape of a demodulation, and the place its subcarriers take in the PRACH grid.
struct ofdm_prach_demodulator_config {
  /// Size of the transform.
  unsigned dft_size = 0;
  /// Number of subcarriers a preamble sequence occupies.
  unsigned sequence_length = 0;
  /// Number of OFDM symbols a time domain occasion holds.
  unsigned nof_symbols = 0;
  /// Number of frequency domain occasions the demodulation covers.
  unsigned nof_fd_occasions = 0;
  /// Number of baseband samples the demodulation reads.
  unsigned input_nof_samples = 0;
  /// Cyclic prefix length of the preamble, in samples.
  unsigned cyclic_prefix_length = 0;
  /// Number of subcarriers the PRACH grid holds.
  unsigned prach_grid_size = 0;
  /// First subcarrier of each frequency domain occasion.
  std::array<unsigned, PRACH_DEMODULATOR_MAX_FD_OCCASIONS> initial_subcarrier = {};
  /// Distance between the OFDM symbols of an occasion in the PRACH grid, in subcarriers.
  unsigned symbol_stride = 0;
  /// Distance between the frequency domain occasions in the PRACH grid, in subcarriers.
  unsigned fd_occasion_stride = 0;
  /// Scaling the transform output is multiplied by.
  float dft_scale = 1.0F;
};

/// \brief Demodulates the PRACH occasions of a slot.
///
/// An instance holds the device memory and the transform plan a demodulation works with, so it is
/// configured once for an occasion shape and reused for every occasion of that shape.
class ofdm_prach_demodulator
{
public:
  /// \brief Creates a demodulator.
  ///
  /// \return A demodulator, or a description of the error.
  static cuda_expected<ofdm_prach_demodulator> create();

  /// Creates a demodulator that holds no state, to be moved into.
  ofdm_prach_demodulator();

  ~ofdm_prach_demodulator();

  ofdm_prach_demodulator(const ofdm_prach_demodulator&)            = delete;
  ofdm_prach_demodulator& operator=(const ofdm_prach_demodulator&) = delete;
  ofdm_prach_demodulator(ofdm_prach_demodulator&& other) noexcept;
  ofdm_prach_demodulator& operator=(ofdm_prach_demodulator&& other) noexcept;

  /// Returns true if the demodulator holds the state a demodulation needs.
  bool is_valid() const;

  /// \brief Sets the occasion shape the demodulator accepts, reserving the memory and the plan it needs.
  ///
  /// \param[in] config Shape of the occasion, and the place its subcarriers take in the PRACH grid.
  /// \param[in] stream Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  cuda_result configure(const ofdm_prach_demodulator_config& config, const cuda_stream& stream);

  /// \brief Queues the demodulation of one time domain occasion.
  ///
  /// \param[out] grid   Subcarriers of every frequency domain occasion and OFDM symbol.
  /// \param[in]  input  Baseband samples of the occasion, cyclic prefix included.
  /// \param[in]  stream Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The subcarriers are available once \ref wait() reports the demodulation has completed.
  cuda_result demodulate(span<cbf16_t> grid, span<const cf_t> input, const cuda_stream& stream);

  /// \brief Queues the demodulation of one time domain occasion held as 16 bit integers.
  ///
  /// \param[out] grid        Subcarriers of every frequency domain occasion and OFDM symbol.
  /// \param[in]  input       Baseband samples of the occasion, cyclic prefix included.
  /// \param[in]  input_scale Scaling that converts a sample into the units the grid holds.
  /// \param[in]  stream      Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  cuda_result demodulate(span<cbf16_t> grid, span<const ci16_t> input, float input_scale, const cuda_stream& stream);

  /// \brief Waits for the queued demodulation to complete, giving up after \c timeout.
  ///
  /// \param[in] timeout Longest the caller waits before treating the demodulation as stuck.
  /// \return A successful result, or a description of the error which covers the demodulation not
  ///         having completed within \c timeout.
  ///
  /// \remark Giving up does not cancel the demodulation. It stays queued and may still write the
  /// grid it was given, so a caller that gives up must not hand that grid on.
  cuda_result wait(std::chrono::microseconds timeout) const;

private:
  class impl;

  explicit ofdm_prach_demodulator(std::unique_ptr<impl> impl_);

  std::unique_ptr<impl> pimpl;
};

/// Returns true if the build and the device can run the accelerated demodulator.
bool is_ofdm_prach_demodulator_available();

} // namespace cuda
} // namespace ocudu
