// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_writer.h"
#include "ocudu/phy/lower/sampling_rate.h"
#include "ocudu/phy/support/resource_grid_reader.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include <chrono>
#include <memory>

namespace ocudu {

/// Parameters an accelerated PDxCH baseband modulator is built from.
struct pdxch_baseband_modulator_accelerator_config {
  /// Subcarrier spacing of the resource grid.
  subcarrier_spacing scs;
  /// Cyclic prefix of the OFDM symbols.
  cyclic_prefix cp;
  /// Sampling rate of the baseband samples.
  sampling_rate srate;
  /// Number of antenna ports the modulation writes.
  unsigned nof_ports;
  /// \brief Linear amplitude scaling factor at the transform output.
  ///
  /// An amplitude of one at the transform output corresponds to the full scale of the samples.
  float scale;
  /// Carrier centre frequency in hertz, which the phase compensation rests on.
  double center_freq_Hz;
  /// Longest a modulation waits for the accelerator before the slot is given up.
  std::chrono::microseconds wait_timeout;
};

/// \brief Modulator of a whole slot of downlink channels, running outside the CPU.
///
/// The lower PHY modulates each OFDM symbol and antenna port in a task of its own. An accelerator
/// takes the slot instead, so the work reaches the device in one submission.
///
/// An implementation maps the resource grid port onto the antenna port of the same index. The
/// lower PHY builds one only for an antenna topology whose beam weights codebook is that mapping.
class pdxch_baseband_modulator_accelerator
{
public:
  /// Default destructor.
  virtual ~pdxch_baseband_modulator_accelerator() = default;

  /// \brief Modulates one slot of the resource grid into baseband samples.
  ///
  /// \param[out] buffer            Baseband samples of every antenna port.
  /// \param[in]  grid              Resource grid the modulation reads.
  /// \param[in]  i_symbol_sf_begin First OFDM symbol of the slot within the subframe.
  /// \param[in]  symbol_sizes      Number of samples of each OFDM symbol of the slot.
  /// \return True if the samples were written, otherwise false.
  virtual bool modulate(baseband_gateway_buffer_writer& buffer,
                        const resource_grid_reader&     grid,
                        unsigned                        i_symbol_sf_begin,
                        span<const unsigned>            symbol_sizes) = 0;

  /// Sets the carrier centre frequency the phase compensation rests on.
  virtual void set_center_frequency(double center_freq_Hz) = 0;
};

/// Returns true if the build and the device can run a PDxCH baseband modulator accelerator backed by
/// CUDA.
bool is_cuda_pdxch_baseband_modulator_accelerator_available();

/// \brief Creates a PDxCH baseband modulator accelerator backed by CUDA.
///
/// \param[in] config Parameters the accelerator is built from.
/// \return An accelerator, or nullptr when the build has no CUDA support and when no device is
///         available.
std::unique_ptr<pdxch_baseband_modulator_accelerator>
create_cuda_pdxch_baseband_modulator_accelerator(const pdxch_baseband_modulator_accelerator_config& config);

} // namespace ocudu
