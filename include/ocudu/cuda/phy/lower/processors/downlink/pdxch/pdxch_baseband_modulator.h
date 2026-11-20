// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Modulation of a downlink resource grid into baseband samples on the GPU, as per TS 38.211,
/// Section 5.3.1.
///
/// The modulator runs an inverse transform for every port and OFDM symbol of a slot, prepends the
/// cyclic prefix, applies the phase compensation and the amplitude gain, and quantizes the result to
/// pairs of 16 bit integers.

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

/// [Implementation-defined] Largest number of OFDM symbols a modulation covers.
static constexpr unsigned PDXCH_MODULATOR_MAX_SYMBOLS = 28;
/// [Implementation-defined] Largest number of ports a modulation writes.
static constexpr unsigned PDXCH_MODULATOR_MAX_PORTS = 8;

/// Shape of a modulation, and the amplitude its samples carry.
struct pdxch_baseband_modulator_config {
  /// Size of the inverse transform.
  unsigned dft_size = 0;
  /// Number of subcarriers the grid holds.
  unsigned nof_subcarriers = 0;
  /// Number of ports the grid holds.
  unsigned nof_ports = 0;
  /// Number of OFDM symbols the modulation covers.
  unsigned nof_symbols = 0;
  /// Number of baseband samples each port receives.
  unsigned nof_samples = 0;
  /// Cyclic prefix length of each OFDM symbol, in samples.
  std::array<unsigned, PDXCH_MODULATOR_MAX_SYMBOLS> cyclic_prefix_lengths = {};
  /// First sample of each OFDM symbol, counted from the start of the modulation.
  std::array<unsigned, PDXCH_MODULATOR_MAX_SYMBOLS> symbol_offsets = {};
  /// \brief Linear amplitude scaling factor at the transform output.
  ///
  /// An amplitude of one at the transform output corresponds to the full scale of the samples.
  float scale = 1.0F;
};

/// \brief Modulates a downlink resource grid into baseband samples.
///
/// An instance holds the device memory, the page-locked staging blocks and the transform plan a
/// modulation works with, so it is configured once for a slot shape and reused for every slot of
/// that shape.
class pdxch_baseband_modulator
{
public:
  /// \brief Creates a modulator.
  ///
  /// \return A modulator, or a description of the error.
  static cuda_expected<pdxch_baseband_modulator> create();

  /// Creates a modulator that holds no state, to be moved into.
  pdxch_baseband_modulator();

  ~pdxch_baseband_modulator();

  pdxch_baseband_modulator(const pdxch_baseband_modulator&)            = delete;
  pdxch_baseband_modulator& operator=(const pdxch_baseband_modulator&) = delete;
  pdxch_baseband_modulator(pdxch_baseband_modulator&& other) noexcept;
  pdxch_baseband_modulator& operator=(pdxch_baseband_modulator&& other) noexcept;

  /// Returns true if the modulator holds the state a modulation needs.
  bool is_valid() const;

  /// \brief Sets the slot shape the modulator accepts, reserving the memory and the plan it needs.
  ///
  /// \param[in] config Shape of the slot, and the amplitude its samples carry.
  /// \param[in] stream Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  cuda_result configure(const pdxch_baseband_modulator_config& config, const cuda_stream& stream);

  /// \brief Queues the modulation of one slot.
  ///
  /// \param[out] samples            Samples of every port, one port after another.
  /// \param[in]  grid               Grid of every port and OFDM symbol, in host memory.
  /// \param[in]  phase_compensation Phase compensation coefficient of each OFDM symbol, as per TS
  ///                                38.211, Section 5.4.
  /// \param[in]  stream             Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The device writes into a page-locked block the modulator owns. \ref wait() copies that
  /// block into \c samples, so the samples are available once the wait reports completion and the
  /// block stays untouched by the caller meanwhile.
  ///
  /// \remark The coefficients rest on the position of the slot within the subframe, so they change
  /// from one slot to the next while the shape stays. They are given here rather than with the shape
  /// so that a slot of a configured shape reserves nothing.
  cuda_result modulate(span<ci16_t>        samples,
                       span<const cbf16_t> grid,
                       span<const cf_t>    phase_compensation,
                       const cuda_stream&  stream);

  /// \brief Waits for the queued modulation to complete, giving up after \c timeout, and copies its
  /// samples out.
  ///
  /// \param[in] timeout Longest the caller waits before treating the modulation as stuck.
  /// \return A successful result, or a description of the error which covers the modulation not
  ///         having completed within \c timeout.
  ///
  /// \remark Giving up does not cancel the modulation. It stays queued and may still write the block
  /// the modulator owns, so the block the caller gave to \ref modulate() is left untouched and the
  /// caller is free to use it.
  cuda_result wait(std::chrono::microseconds timeout);

private:
  class impl;

  explicit pdxch_baseband_modulator(std::unique_ptr<impl> impl_);

  std::unique_ptr<impl> pimpl;
};

/// Returns true if the build and the device can run the accelerated modulator.
bool is_pdxch_baseband_modulator_available();

} // namespace cuda
} // namespace ocudu
