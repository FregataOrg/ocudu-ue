// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_reader.h"
#include "ocudu/phy/lower/sampling_rate.h"
#include "ocudu/phy/support/resource_grid_writer.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include <chrono>
#include <memory>

namespace ocudu {

/// Parameters an accelerated PUxCH baseband demodulator is built from.
struct puxch_baseband_demodulator_accelerator_config {
  /// Subcarrier spacing of the resource grid.
  subcarrier_spacing scs;
  /// Cyclic prefix of the OFDM symbols.
  cyclic_prefix cp;
  /// Sampling rate of the baseband samples.
  sampling_rate srate;
  /// Number of antenna ports the demodulation reads.
  unsigned nof_ports;
  /// Number of samples the transform window is advanced by.
  unsigned nof_samples_window_offset;
  /// Scaling factor at the transform output.
  float scale;
  /// Carrier centre frequency in hertz, which the phase compensation rests on.
  double center_freq_Hz;
  /// Longest a demodulation waits for the accelerator before the OFDM symbol is given up.
  std::chrono::microseconds wait_timeout;
};

/// \brief Demodulator of one OFDM symbol of every antenna port, running outside the CPU.
///
/// The lower PHY demodulates each antenna port of an OFDM symbol in a task of its own. An
/// accelerator takes the ports of the symbol together, so the work reaches the device in one
/// submission.
///
/// The samples of an OFDM symbol arrive one symbol at a time, which is the largest batch the
/// receive path can form without holding a demodulated symbol back from the upper layers.
class puxch_baseband_demodulator_accelerator
{
public:
  /// Default destructor.
  virtual ~puxch_baseband_demodulator_accelerator() = default;

  /// \brief Demodulates one OFDM symbol of every antenna port into the resource grid.
  ///
  /// \param[out] grid        Resource grid the subcarriers are written into.
  /// \param[in]  samples     Baseband samples of the OFDM symbol, one channel per antenna port.
  /// \param[in]  i_symbol_sf OFDM symbol within the subframe the samples carry.
  /// \return True if the subcarriers were written, otherwise false.
  virtual bool
  demodulate(resource_grid_writer& grid, const baseband_gateway_buffer_reader& samples, unsigned i_symbol_sf) = 0;

  /// Sets the carrier centre frequency the phase compensation rests on.
  virtual void set_center_frequency(double center_freq_Hz) = 0;
};

/// Returns true if the build and the device can run a PUxCH baseband demodulator accelerator backed
/// by CUDA.
bool is_cuda_puxch_baseband_demodulator_accelerator_available();

/// \brief Creates a PUxCH baseband demodulator accelerator backed by CUDA.
///
/// \param[in] config Parameters the accelerator is built from.
/// \return An accelerator, or nullptr when the build has no CUDA support and when no device is
///         available.
std::unique_ptr<puxch_baseband_demodulator_accelerator>
create_cuda_puxch_baseband_demodulator_accelerator(const puxch_baseband_demodulator_accelerator_config& config);

} // namespace ocudu
