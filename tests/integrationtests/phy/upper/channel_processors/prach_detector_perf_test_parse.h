// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/expected.h"
#include "ocudu/ran/prach/prach_constants.h"
#include "ocudu/ran/prach/prach_format_type.h"
#include "ocudu/ran/prach/prach_subcarrier_spacing.h"
#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

namespace ocudu {

/// Maximum number of simultaneous preambles in an occasion of the PRACH detector performance test.
constexpr unsigned prach_detector_perf_test_max_nof_preambles = 32;

/// PRACH detector performance test configuration parsed from CLI11.
struct prach_detector_perf_test_configuration {
  /// Number of occasions per point.
  uint64_t nof_repetitions = 1000;
  /// Noise powers relative to the nominal preamble power, in decibels. One point per value.
  std::vector<float> list_noise_level_dB = {-10.0F};
  /// Numbers of simultaneous preambles. One point per value.
  std::vector<unsigned> list_nof_preambles = {1};
  /// Number of preamble indices the transmitted preambles are drawn from, starting at zero.
  unsigned nof_preamble_indices = prach_constants::MAX_NUM_PREAMBLES;
  /// PRACH format.
  prach_format_type format = prach_format_type::zero;
  /// Random access subcarrier spacing for short preambles. Long preambles use the one of their format.
  prach_subcarrier_spacing short_ra_scs = prach_subcarrier_spacing::kHz30;
  /// Zero correlation zone configuration index.
  unsigned zero_correlation_zone = 0;
  /// Number of receive ports.
  unsigned nof_rx_ports = 1;
  /// Root sequence index.
  unsigned root_sequence_index = 0;
  /// Maximum preamble delay, drawn uniformly per preamble from zero.
  std::chrono::duration<double, std::micro> max_delay{0.0};
  /// Preamble power range in decibels, drawn uniformly per preamble from zero to minus this value.
  float power_range_dB = 6.0F;
  /// Doppler frequency offset in hertz, applied with a random sign per preamble.
  double doppler_Hz = 0.0;
  /// Time advance error tolerance for a fine detection.
  std::chrono::duration<double, std::micro> ta_tolerance{1.04};
  /// Preamble power error tolerance for a fine detection, in decibels.
  double power_tolerance_dB = 3.0;
  /// Pseudo-random generator seed.
  unsigned seed = 0;
  /// DFT type of the detector.
  std::string dft_type = "auto";
  /// Detection threshold scaling.
  float threshold_scaling = 1.0F;
  /// Target probability of false alarm of the calibration mode. Zero disables the calibration mode.
  float calibration_target_fa = 0.0F;
  /// Prints the probability of detection per preamble index.
  bool verbose = false;
};

/// \brief Parses CLI11 arguments into a \c prach_detector_perf_test_configuration.
///
/// \return The test configuration if the parsing succeeds, otherwise the process exit code (zero if the help was
/// requested).
expected<prach_detector_perf_test_configuration, int> parse_configuration(int argc, char** argv);

} // namespace ocudu
