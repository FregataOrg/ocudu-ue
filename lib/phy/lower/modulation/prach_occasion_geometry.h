// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/lower/modulation/ofdm_prach_demodulator.h"
#include "ocudu/phy/lower/sampling_rate.h"
#include "ocudu/ran/prach/prach_frequency_mapping.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/ran/prach/prach_subcarrier_spacing.h"
#include "ocudu/ran/resource_block.h"
#include "ocudu/support/ocudu_assert.h"
#include <cmath>

namespace ocudu {

/// Place one PRACH time domain occasion takes in the receive window and in the PRACH grid.
struct prach_occasion_geometry {
  /// Subcarrier spacing of the preamble.
  prach_subcarrier_spacing scs;
  /// Size of the transform the preamble is demodulated with.
  unsigned dft_size;
  /// First sample of the occasion, counted from the start of the receive window.
  unsigned sample_offset;
  /// Number of samples the occasion holds, cyclic prefix included.
  unsigned nof_samples;
  /// Cyclic prefix length of the preamble, in samples.
  unsigned cyclic_prefix_length;
  /// Number of OFDM symbols the preamble holds.
  unsigned nof_symbols;
  /// Number of subcarriers a preamble sequence occupies.
  unsigned sequence_length;
  /// Number of subcarriers the PRACH grid holds.
  unsigned prach_grid_size;
  /// Number of resource blocks a frequency domain occasion occupies.
  unsigned nof_rb_ra;
  /// Offset of a sequence within its first resource block, in subcarriers.
  unsigned k_bar;
  /// Ratio between the uplink subcarrier spacing and the preamble subcarrier spacing.
  unsigned K;
  /// \brief Scaling the transform output is multiplied by.
  ///
  /// It is the inverse of the square root of the transform size, which leaves the energy of the
  /// output equal to the energy of the samples inside the transform window.
  float dft_scale;
};

/// \brief Returns the place a PRACH time domain occasion takes, as per TS 38.211, Section 5.3.2.
///
/// \param[in] config        Parameters of the PRACH slot the occasion belongs to.
/// \param[in] srate         Sampling rate of the baseband samples.
/// \param[in] i_td_occasion Time domain occasion within the slot.
/// \return The place the occasion takes.
inline prach_occasion_geometry get_prach_occasion_geometry(const ofdm_prach_demodulator::configuration& config,
                                                           sampling_rate                                srate,
                                                           unsigned                                     i_td_occasion)
{
  // Cyclic prefix extension for short preambles at 0 and 0.5 ms from the start of the subframe.
  static constexpr phy_time_unit sixteen_kappa = phy_time_unit::from_units_of_kappa(16);

  // Assumes that each slot has 14 OFDM symbols.
  static constexpr unsigned nof_ofdm_symbols_slot = 14;

  subcarrier_spacing pusch_scs    = to_subcarrier_spacing(config.slot.numerology());
  unsigned           pusch_scs_Hz = scs_to_khz(pusch_scs) * 1000;

  phy_time_unit pusch_symbol_duration = phy_time_unit::from_units_of_kappa((144U + 2048U) >> config.slot.numerology());

  bool is_last_occasion = (i_td_occasion == (config.nof_td_occasions - 1));

  // Get preamble information for the time occasion.
  prach_preamble_information preamble_info =
      is_long_preamble(config.format)
          ? get_prach_preamble_long_info(config.format)
          : get_prach_preamble_short_info(config.format, to_ra_subcarrier_spacing(pusch_scs), is_last_occasion);

  // Calculate time-domain occasion symbol start.
  unsigned t_occasion_start_symbol = config.start_symbol + get_preamble_duration(config.format) * i_td_occasion;

  // Calculate time-domain occasion start time relative to the beginning of the slot.
  phy_time_unit t_occasion_start = pusch_symbol_duration * t_occasion_start_symbol;

  // Calculate the slot start time within the subframe.
  phy_time_unit t_slot_start = pusch_symbol_duration * config.slot.subframe_slot_index() * nof_ofdm_symbols_slot;

  // Calculate time-domain occasion start time relative to the beginning of the subframe.
  phy_time_unit t_ra_start = t_occasion_start + t_slot_start;

  // Apply correction of the beginning of the window for 1.25, 5, 15 and 30kHz subcarrier spacing.
  if ((preamble_info.scs == prach_subcarrier_spacing::kHz1_25) ||
      (preamble_info.scs == prach_subcarrier_spacing::kHz5) || (preamble_info.scs == prach_subcarrier_spacing::kHz15) ||
      (preamble_info.scs == prach_subcarrier_spacing::kHz30)) {
    // Add sixteen kappa units if the symbol doesn't start at the beginning of the slot.
    if (t_occasion_start > phy_time_unit::from_seconds(0.0)) {
      t_occasion_start += sixteen_kappa;
    }

    // Add sixteen kappa units if the symbol starts more than 0.5 ms after the beginning of the slot.
    if (t_occasion_start > phy_time_unit::from_seconds(0.5e-3)) {
      t_occasion_start += sixteen_kappa;
    }
  }

  // Calculate time-domain occasion end time.
  phy_time_unit t_ra_end = t_ra_start + preamble_info.cp_length + preamble_info.symbol_length();

  // Add sixteen kappa to the cyclic prefix length if ...
  if (is_short_preamble(preamble_info.scs)) {
    // The occasion overlaps with time zero.
    if ((t_ra_start <= phy_time_unit::from_seconds(0.0)) && (t_ra_end >= phy_time_unit::from_seconds(0.0))) {
      preamble_info.cp_length += sixteen_kappa;
    }
    // The occasion overlaps with time 0.5ms from the beginning of the subframe.
    if ((t_ra_start <= phy_time_unit::from_seconds(0.5e-3)) && (t_ra_end >= phy_time_unit::from_seconds(0.5e-3))) {
      preamble_info.cp_length += sixteen_kappa;
    }
  }

  // Calculate occasion duration.
  phy_time_unit occasion_duration = preamble_info.cp_length + preamble_info.symbol_length();

  // Get frequency mapping information, common for all frequency-domain occasions.
  prach_frequency_mapping_information freq_mapping_info = prach_frequency_mapping_get(preamble_info.scs, pusch_scs);
  ocudu_assert(freq_mapping_info.nof_rb_ra != PRACH_FREQUENCY_MAPPING_INFORMATION_RESERVED.nof_rb_ra,
               "The PRACH and PUSCH subcarrier spacing combination resulted in a reserved configuration.");
  ocudu_assert(freq_mapping_info.k_bar != PRACH_FREQUENCY_MAPPING_INFORMATION_RESERVED.k_bar,
               "The PRACH and PUSCH subcarrier spacing combination resulted in a reserved configuration.");

  unsigned prach_scs_Hz = ra_scs_to_Hz(preamble_info.scs);
  unsigned dft_size     = srate.get_dft_size(prach_scs_Hz);
  unsigned K            = pusch_scs_Hz / prach_scs_Hz;

  prach_occasion_geometry geometry = {};
  geometry.scs                     = preamble_info.scs;
  geometry.dft_size                = dft_size;
  geometry.sample_offset           = t_occasion_start.to_samples(srate.to_Hz());
  geometry.nof_samples             = occasion_duration.to_samples(srate.to_Hz());
  geometry.cyclic_prefix_length    = preamble_info.cp_length.to_samples(srate.to_Hz());
  geometry.nof_symbols             = preamble_info.nof_symbols;
  geometry.sequence_length         = preamble_info.sequence_length;
  geometry.prach_grid_size         = config.nof_prb_ul_grid * K * NOF_SUBCARRIERS_PER_RB;
  geometry.nof_rb_ra               = freq_mapping_info.nof_rb_ra;
  geometry.k_bar                   = freq_mapping_info.k_bar;
  geometry.K                       = K;
  geometry.dft_scale               = 1.0F / std::sqrt(static_cast<float>(dft_size));

  ocudu_assert(dft_size > geometry.prach_grid_size,
               "DFT size {} for PRACH SCS {} is not sufficient for K={}, N_RB={}. The minimum expected DFT size is {}.",
               dft_size,
               prach_scs_Hz,
               K,
               config.nof_prb_ul_grid,
               geometry.prach_grid_size);

  return geometry;
}

/// \brief Returns the first subcarrier a frequency domain occasion occupies in the PRACH grid.
///
/// \param[in] geometry      Place the time domain occasion takes.
/// \param[in] rb_offset     PRACH frequency location.
/// \param[in] i_fd_occasion Frequency domain occasion within the time domain occasion.
/// \return The subcarrier the sequence starts at.
inline unsigned
get_prach_initial_subcarrier(const prach_occasion_geometry& geometry, unsigned rb_offset, unsigned i_fd_occasion)
{
  unsigned k_start =
      geometry.K * NOF_SUBCARRIERS_PER_RB * (rb_offset + geometry.nof_rb_ra * i_fd_occasion) + geometry.k_bar;
  ocudu_assert(k_start + geometry.sequence_length < geometry.prach_grid_size,
               "Start subcarrier {} plus sequence length {} exceeds PRACH grid size {}.",
               k_start,
               geometry.sequence_length,
               geometry.prach_grid_size);

  return k_start;
}

} // namespace ocudu
