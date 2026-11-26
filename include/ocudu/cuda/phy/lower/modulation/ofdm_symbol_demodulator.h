// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Demodulation of uplink OFDM symbols on the GPU, as per TS 38.211, Section 5.3.1.
///
/// The demodulator transforms the samples of every port and OFDM symbol it is given, and writes the
/// subcarriers they carry into an uplink resource grid.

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

/// [Implementation-defined] Largest number of ports a demodulation covers.
static constexpr unsigned SYMBOL_DEMODULATOR_MAX_PORTS = 8;
/// [Implementation-defined] Largest number of OFDM symbols a demodulation covers.
static constexpr unsigned SYMBOL_DEMODULATOR_MAX_SYMBOLS = 14;

/// Shape of a demodulation, and the place its subcarriers take in the resource grid.
struct ofdm_symbol_demodulator_config {
  /// Size of the transform.
  unsigned dft_size = 0;
  /// Number of subcarriers the demodulation extracts from a transform.
  unsigned nof_subcarriers = 0;
  /// Number of ports the demodulation covers.
  unsigned nof_ports = 0;
  /// Number of OFDM symbols the demodulation covers.
  unsigned nof_symbols = 0;
  /// Number of subcarriers the grid holds.
  unsigned grid_nof_subcarriers = 0;
  /// Number of ports the grid holds.
  unsigned grid_nof_ports = 0;
  /// Number of OFDM symbols the grid holds.
  unsigned grid_nof_symbols = 0;
  /// OFDM symbol of the grid the first demodulated symbol is written to.
  unsigned initial_grid_symbol = 0;
  /// Port of the grid each demodulated port is written to.
  std::array<unsigned, SYMBOL_DEMODULATOR_MAX_PORTS> grid_ports = {};
  /// Distance between the start of a transform window and the start of its OFDM symbol, in samples.
  unsigned window_offset = 0;
  /// Scaling the transform output is multiplied by.
  float dft_scale = 1.0F;
};

/// \brief Demodulates the OFDM symbols of an uplink slot.
///
/// An instance holds the device memory and the transform plan a demodulation works with, so it is
/// configured once for a symbol shape and reused for every batch of that shape.
class ofdm_symbol_demodulator
{
public:
  /// \brief Creates a demodulator.
  ///
  /// \return A demodulator, or a description of the error.
  static cuda_expected<ofdm_symbol_demodulator> create();

  /// Creates a demodulator that holds no state, to be moved into.
  ofdm_symbol_demodulator();

  ~ofdm_symbol_demodulator();

  ofdm_symbol_demodulator(const ofdm_symbol_demodulator&)            = delete;
  ofdm_symbol_demodulator& operator=(const ofdm_symbol_demodulator&) = delete;
  ofdm_symbol_demodulator(ofdm_symbol_demodulator&& other) noexcept;
  ofdm_symbol_demodulator& operator=(ofdm_symbol_demodulator&& other) noexcept;

  /// Returns true if the demodulator holds the state a demodulation needs.
  bool is_valid() const;

  /// \brief Sets the symbol shape the demodulator accepts, reserving the memory and the plan it needs.
  ///
  /// \param[in] config Shape of the symbols, and the place their subcarriers take in the grid.
  /// \param[in] stream Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  cuda_result configure(const ofdm_symbol_demodulator_config& config, const cuda_stream& stream);

  /// \brief Queues the demodulation of one batch of OFDM symbols.
  ///
  /// \param[out] grid               Grid the subcarriers are written into, reachable from the device.
  /// \param[in]  windows            Transform window of each OFDM symbol and port, the symbol
  ///                                varying slowest, each as long as the transform.
  /// \param[in]  phase_compensation Phase compensation coefficient of each OFDM symbol, as per TS
  ///                                38.211, Section 5.4.
  /// \param[in]  input_scale        Scaling that converts a sample into the units the grid holds.
  /// \param[in]  stream             Stream the work is queued on.
  /// \return A successful result, or a description of the error.
  ///
  /// \remark The subcarriers are available once \ref wait() reports the demodulation has completed.
  ///
  /// \remark The coefficients rest on the position of the OFDM symbols within the subframe, so they
  /// change from one batch to the next while the shape stays. They are given here rather than with
  /// the shape so that a batch of a configured shape reserves nothing.
  cuda_result demodulate(span<cbf16_t>                  grid,
                         span<const span<const ci16_t>> windows,
                         span<const cf_t>               phase_compensation,
                         float                          input_scale,
                         const cuda_stream&             stream);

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

  explicit ofdm_symbol_demodulator(std::unique_ptr<impl> impl_);

  std::unique_ptr<impl> pimpl;
};

/// Returns true if the build and the device can run the accelerated demodulator.
bool is_ofdm_symbol_demodulator_available();

} // namespace cuda
} // namespace ocudu
