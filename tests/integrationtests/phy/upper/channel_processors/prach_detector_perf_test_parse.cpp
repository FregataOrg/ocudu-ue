// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "prach_detector_perf_test_parse.h"
#include "ocudu/adt/format.h"
#include "CLI/CLI11.hpp"
#include <algorithm>

namespace ocudu {

expected<prach_detector_perf_test_configuration, int> parse_configuration(int argc, char** argv)
{
  CLI::App                               app{"OCUDU PRACH detector performance test"};
  prach_detector_perf_test_configuration cfg;

  app.option_defaults()->always_capture_default();

  app.add_option("-R,--repetitions", cfg.nof_repetitions, "Number of occasions per point")
      ->check(CLI::Range(uint64_t(1), std::numeric_limits<uint64_t>::max()));

  app.add_option("-N,--noise-levels",
                 cfg.list_noise_level_dB,
                 "Comma-separated list of noise powers relative to the nominal preamble power in dB")
      ->delimiter(',')
      ->allow_extra_args(false);

  app.add_option("-P,--preambles", cfg.list_nof_preambles, "Comma-separated list of numbers of simultaneous preambles")
      ->delimiter(',')
      ->allow_extra_args(false)
      ->check(CLI::Range(1U, prach_detector_perf_test_max_nof_preambles));

  app.add_option("-I,--preamble-indices",
                 cfg.nof_preamble_indices,
                 "Number of preamble indices the transmitted preambles are drawn from, starting at 0")
      ->check(CLI::Range(1U, prach_constants::MAX_NUM_PREAMBLES));

  app.add_option_function<std::string>(
         "-f,--format",
         [&cfg](const std::string& value) { cfg.format = to_prach_format_type(value.c_str()); },
         "PRACH format")
      ->check([](const std::string& value) {
        return (to_prach_format_type(value.c_str()) != prach_format_type::invalid)
                   ? std::string()
                   : fmt::format("Invalid PRACH format '{}'", value);
      })
      ->default_str(to_string(cfg.format));

  app.add_option_function<unsigned>(
         "-s,--short-scs",
         [&cfg](unsigned value) { cfg.short_ra_scs = to_ra_subcarrier_spacing(value * 1000); },
         "Random access subcarrier spacing in kHz for short preambles")
      ->check(CLI::IsMember({15U, 30U, 60U, 120U}))
      ->default_str("30");

  app.add_option("-z,--zcz", cfg.zero_correlation_zone, "Zero correlation zone configuration index")
      ->check(CLI::Range(0U, 15U));

  app.add_option("-p,--ports", cfg.nof_rx_ports, "Number of receive ports")->check(CLI::PositiveNumber);

  app.add_option("-r,--root", cfg.root_sequence_index, "Root sequence index")->check(CLI::Range(0U, 837U));

  app.add_option_function<double>(
         "-d,--max-delay-us",
         [&cfg](double value) { cfg.max_delay = std::chrono::duration<double, std::micro>(value); },
         "Maximum preamble delay in microseconds, drawn uniformly per preamble from 0")
      ->check(CLI::NonNegativeNumber)
      ->default_str(fmt::format("{}", cfg.max_delay.count()));

  app.add_option("-A,--power-range-db",
                 cfg.power_range_dB,
                 "Preamble power range in dB, drawn uniformly per preamble from 0 to minus this value")
      ->check(CLI::NonNegativeNumber);

  app.add_option(
         "-F,--doppler-hz", cfg.doppler_Hz, "Doppler frequency offset in Hz, applied with a random sign per preamble")
      ->check(CLI::NonNegativeNumber);

  app.add_option_function<double>(
         "-e,--ta-tolerance-us",
         [&cfg](double value) { cfg.ta_tolerance = std::chrono::duration<double, std::micro>(value); },
         "Time advance error tolerance for a fine detection in microseconds")
      ->check(CLI::NonNegativeNumber)
      ->default_str(fmt::format("{}", cfg.ta_tolerance.count()));

  app.add_option("-W,--power-tolerance-db", cfg.power_tolerance_dB, "Power error tolerance for a fine detection in dB")
      ->check(CLI::NonNegativeNumber);

  app.add_option("-S,--seed", cfg.seed, "Pseudo-random generator seed");

  app.add_option("-T,--dft-type", cfg.dft_type, "DFT type of the detector: auto, hwy, fftw, fftz, generic");

  app.add_option("-t,--threshold-scaling", cfg.threshold_scaling, "Detection threshold scaling")
      ->check(CLI::PositiveNumber);

  app.add_option("-C,--calibrate",
                 cfg.calibration_target_fa,
                 "Calibration mode: report the threshold scaling for the given probability of false alarm")
      ->check(CLI::Range(0.0F, 1.0F));

  app.add_flag("-v,--verbose", cfg.verbose, "Print the probability of detection per preamble index");

  try {
    app.parse(argc, argv);
  } catch (const CLI::ParseError& e) {
    return make_unexpected(app.exit(e));
  }

  // Checks between options.
  unsigned max_nof_preambles = std::min(prach_detector_perf_test_max_nof_preambles, cfg.nof_preamble_indices);
  for (unsigned nof_preambles : cfg.list_nof_preambles) {
    if (nof_preambles > max_nof_preambles) {
      fmt::print(stderr,
                 "The number of preambles (i.e., {}) exceeds the number of preamble indices (i.e., {}).\n",
                 nof_preambles,
                 cfg.nof_preamble_indices);
      return make_unexpected(EXIT_FAILURE);
    }
  }
  if (cfg.calibration_target_fa >= 1.0F) {
    fmt::print(stderr, "The target probability of false alarm must be lower than 1.\n");
    return make_unexpected(EXIT_FAILURE);
  }

  return cfg;
}

} // namespace ocudu
