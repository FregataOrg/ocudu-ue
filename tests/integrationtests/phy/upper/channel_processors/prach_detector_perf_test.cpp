// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief PRACH detector performance test.
///
/// Generates frequency-domain PRACH occasions carrying a number of simultaneous preambles in AWGN. Each preamble has
/// its own power, delay, Doppler frequency offset and random phase per port. For each noise level and number of
/// preambles, it measures:
/// - the probability of coarse detection, as the fraction of transmitted preambles detected with the right index;
/// - the probability of fine detection, as the fraction of transmitted preambles detected with the right index, and
///   time advance and power errors within the tolerances (TS38.141-1 Section 8.4.1 sets the time advance tolerance);
/// - the probability of false alarm, as the fraction of noise-only occasions with at least one detection (TS38.141-1
///   Section 8.4.1);
/// - the false detections, that is, detected preambles that were not transmitted, also those whose cyclic shift is
///   next to the one of a transmitted preamble; and
/// - the time advance and power errors.
///
/// In calibration mode, the test only generates noise and reports the factor by which the detection threshold must be
/// scaled to reach a target probability of false alarm.

#include "prach_detector_perf_test_parse.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/phy/upper/channel_processors/prach/factories.h"
#include "ocudu/phy/upper/channel_processors/prach/formatters.h"
#include "ocudu/ran/prach/prach_constants.h"
#include "ocudu/ran/prach/prach_cyclic_shifts.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/math/complex_normal_random.h"
#include "ocudu/support/math/pow2_utils.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace ocudu;

/// Detection threshold scaling used in calibration mode, so that the detector reports the metric of every window.
static constexpr float calibration_threshold_scaling = 1e-6F;

namespace {

/// Statistics accumulated over all the occasions of a point.
struct point_statistics {
  /// Number of transmitted preambles.
  uint64_t nof_transmitted = 0;
  /// Transmitted preambles detected with the right index (coarse detection).
  uint64_t nof_detected_coarse = 0;
  /// Transmitted preambles detected with the right index, and time advance and power errors within the tolerances
  /// (fine detection).
  uint64_t nof_detected_fine = 0;
  /// Total number of detections.
  uint64_t nof_detections = 0;
  /// Detections of preambles that were not transmitted.
  uint64_t nof_false = 0;
  /// False detections whose cyclic shift follows the one of a transmitted preamble.
  uint64_t nof_false_next = 0;
  /// False detections whose cyclic shift precedes the one of a transmitted preamble.
  uint64_t nof_false_prev = 0;
  /// Occasions with at least one false detection.
  uint64_t nof_occasions_with_false = 0;
  /// Sum of the squared time advance errors of the coarse detections, in squared seconds.
  double sum_ta_error_sq_s = 0.0;
  /// Sum of the power errors of the coarse detections, in decibels.
  double sum_power_error_dB = 0.0;
  /// Sum of the squared power errors of the coarse detections, in squared decibels.
  double sum_power_error_sq_dB = 0.0;
  /// Number of transmissions per preamble index.
  std::array<uint64_t, prach_constants::MAX_NUM_PREAMBLES> nof_transmitted_per_index = {};
  /// Fine detections per preamble index.
  std::array<uint64_t, prach_constants::MAX_NUM_PREAMBLES> nof_detected_per_index = {};
};

/// Preamble indices sharing a root sequence, which differ only in their cyclic shift.
struct root_sequence_layout {
  /// Number of preambles generated from each root sequence. Preambles of different roots are not neighbors.
  unsigned nof_shifts;

  /// Returns the preamble whose cyclic shift precedes the one of the given preamble in the same root sequence.
  std::optional<unsigned> previous(unsigned preamble_index) const
  {
    if (nof_shifts < 2) {
      return std::nullopt;
    }
    unsigned first = (preamble_index / nof_shifts) * nof_shifts;
    unsigned index = first + (preamble_index - first + nof_shifts - 1) % nof_shifts;
    if (index >= prach_constants::MAX_NUM_PREAMBLES) {
      return std::nullopt;
    }
    return index;
  }

  /// Returns the preamble whose cyclic shift follows the one of the given preamble in the same root sequence.
  std::optional<unsigned> next(unsigned preamble_index) const
  {
    if (nof_shifts < 2) {
      return std::nullopt;
    }
    unsigned first = (preamble_index / nof_shifts) * nof_shifts;
    unsigned index = first + (preamble_index - first + 1) % nof_shifts;
    if (index >= prach_constants::MAX_NUM_PREAMBLES) {
      return std::nullopt;
    }
    return index;
  }
};

/// Applies a frequency offset to a frequency-domain PRACH sequence within one symbol.
///
/// The sequence goes to the time domain over an oversampled grid, where the offset is a phase rotation, and back. The
/// result includes the leakage between subcarriers. The energy leaked outside the sequence is lost.
class frequency_offset_emulator
{
public:
  /// Creates the DFTs for sequences of the given length.
  frequency_offset_emulator(dft_processor_factory& factory, unsigned sequence_length) :
    // Twice the sequence length keeps the leakage that wraps around the grid below -50 dB.
    dft_size(to_next_pow2(2 * sequence_length))
  {
    idft = factory.create({.size = dft_size, .dir = dft_processor::direction::INVERSE});
    dft  = factory.create({.size = dft_size, .dir = dft_processor::direction::DIRECT});
    report_fatal_error_if_not(idft && dft, "Failed to create the DFTs of size {} for the frequency offset.", dft_size);
  }

  /// Shifts the sequence, centered at DC, by the given number of subcarriers, not necessarily an integer.
  void apply(span<cf_t> sequence, double offset)
  {
    unsigned half = sequence.size() / 2;

    span<cf_t> idft_input = idft->get_input();
    std::fill(idft_input.begin(), idft_input.end(), cf_t());
    for (unsigned i_re = 0, i_re_end = sequence.size(); i_re != i_re_end; ++i_re) {
      idft_input[(i_re + dft_size - half) % dft_size] = sequence[i_re];
    }
    span<const cf_t> time = idft->run();

    span<cf_t> dft_input = dft->get_input();
    for (unsigned i_sample = 0; i_sample != dft_size; ++i_sample) {
      double phase        = 2.0 * M_PI * offset * static_cast<double>(i_sample) / static_cast<double>(dft_size);
      dft_input[i_sample] = time[i_sample] * std::polar(1.0F / static_cast<float>(dft_size), static_cast<float>(phase));
    }
    span<const cf_t> frequency = dft->run();

    for (unsigned i_re = 0, i_re_end = sequence.size(); i_re != i_re_end; ++i_re) {
      sequence[i_re] = frequency[(i_re + dft_size - half) % dft_size];
    }
  }

private:
  /// Size of the time-domain grid.
  unsigned dft_size;
  /// Transform to the time domain.
  std::unique_ptr<dft_processor> idft;
  /// Transform back to the frequency domain.
  std::unique_ptr<dft_processor> dft;
};

} // namespace

/// Writes one occasion into the PRACH buffer.
///
/// Each transmitted preamble has the given amplitude, delay and frequency offset, and an independent random phase per
/// port. The noise is independent per port and symbol.
static void generate_occasion(prach_buffer&                          buffer,
                              span<const std::vector<cf_t>>          sequences,
                              span<const unsigned>                   preamble_indices,
                              span<const float>                      amplitudes,
                              span<const double>                     delays_s,
                              span<const double>                     frequency_offsets,
                              frequency_offset_emulator*             offset_emulator,
                              unsigned                               nof_symbols,
                              double                                 ra_scs_Hz,
                              float                                  noise_std,
                              std::mt19937&                          rgen,
                              complex_normal_distribution<cf_t>&     noise_dist,
                              std::uniform_real_distribution<float>& phase_dist)
{
  unsigned L_ra          = sequences.front().size();
  int      half          = static_cast<int>(L_ra / 2);
  unsigned nof_preambles = preamble_indices.size();
  bool     with_offset   = !frequency_offsets.empty();

  // The received preambles differ between ports and symbols only by a phase.
  std::vector<cf_t> received(nof_preambles * L_ra);
  for (unsigned i_preamble = 0; i_preamble != nof_preambles; ++i_preamble) {
    span<const cf_t> sequence = sequences[preamble_indices[i_preamble]];
    span<cf_t>       preamble = span<cf_t>(received).subspan(i_preamble * L_ra, L_ra);
    // A delay is a linear phase ramp across the subcarriers. The sequence is centered at DC.
    double phase_step = -2.0 * M_PI * ra_scs_Hz * delays_s[i_preamble];
    for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
      auto phase     = static_cast<float>(phase_step * (static_cast<int>(i_re) - half));
      preamble[i_re] = sequence[i_re] * std::polar(amplitudes[i_preamble], phase);
    }
    if (with_offset) {
      offset_emulator->apply(preamble, frequency_offsets[i_preamble]);
    }
  }

  std::vector<float> port_phases(nof_preambles);
  std::vector<cf_t>  occasion(L_ra);
  for (unsigned i_port = 0, nof_ports = buffer.get_max_nof_ports(); i_port != nof_ports; ++i_port) {
    std::generate(port_phases.begin(), port_phases.end(), [&]() { return phase_dist(rgen); });

    for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
      // The symbols repeat back to back after a single cyclic prefix, so a frequency offset advances the phase by a
      // whole number of cycles of the offset per symbol. Without offset, all symbols are equal.
      if ((i_symbol == 0) || with_offset) {
        std::fill(occasion.begin(), occasion.end(), cf_t());
        for (unsigned i_preamble = 0; i_preamble != nof_preambles; ++i_preamble) {
          double           symbol_phase = with_offset ? 2.0 * M_PI * frequency_offsets[i_preamble] * i_symbol : 0.0;
          cf_t             rotation     = std::polar(1.0F, static_cast<float>(port_phases[i_preamble] + symbol_phase));
          span<const cf_t> preamble     = span<const cf_t>(received).subspan(i_preamble * L_ra, L_ra);
          for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
            occasion[i_re] += preamble[i_re] * rotation;
          }
        }
      }

      span<cbf16_t> symbol = buffer.get_symbol(i_port, 0, 0, i_symbol);
      for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
        symbol[i_re] = to_cbf16(occasion[i_re] + noise_std * noise_dist(rgen));
      }
    }
  }
}

/// Accumulates the detection statistics of one occasion.
static void evaluate_occasion(point_statistics&                         stats,
                              const root_sequence_layout&               layout,
                              std::chrono::duration<double, std::micro> ta_tolerance,
                              double                                    power_tolerance_dB,
                              span<const unsigned>                      preamble_indices,
                              span<const float>                         amplitudes,
                              span<const double>                        delays_s,
                              const prach_detection_result&             result)
{
  auto find_transmitted = [&preamble_indices](std::optional<unsigned> preamble_index) {
    if (!preamble_index.has_value()) {
      return preamble_indices.end();
    }
    return std::find(preamble_indices.begin(), preamble_indices.end(), *preamble_index);
  };

  stats.nof_transmitted += preamble_indices.size();
  stats.nof_detections += result.preambles.size();
  for (unsigned preamble_index : preamble_indices) {
    ++stats.nof_transmitted_per_index[preamble_index];
  }

  bool occasion_with_false = false;
  for (const prach_detection_result::preamble_indication& indication : result.preambles) {
    const auto* it = find_transmitted(indication.preamble_index);
    if (it != preamble_indices.end()) {
      ++stats.nof_detected_coarse;
      auto   i_tx       = static_cast<unsigned>(std::distance(preamble_indices.begin(), it));
      double ta_error_s = indication.time_advance.to_seconds() - delays_s[i_tx];
      stats.sum_ta_error_sq_s += ta_error_s * ta_error_s;
      // The received power per resource element is the squared amplitude, as the noise does not count.
      double power_error_dB = indication.preamble_power_dB - 20.0 * std::log10(amplitudes[i_tx]);
      stats.sum_power_error_dB += power_error_dB;
      stats.sum_power_error_sq_dB += power_error_dB * power_error_dB;
      if ((std::abs(ta_error_s) <= std::chrono::duration<double>(ta_tolerance).count()) &&
          (std::abs(power_error_dB) <= power_tolerance_dB)) {
        ++stats.nof_detected_fine;
        ++stats.nof_detected_per_index[indication.preamble_index];
      }
      continue;
    }

    ++stats.nof_false;
    occasion_with_false = true;
    if (find_transmitted(layout.previous(indication.preamble_index)) != preamble_indices.end()) {
      ++stats.nof_false_next;
    } else if (find_transmitted(layout.next(indication.preamble_index)) != preamble_indices.end()) {
      ++stats.nof_false_prev;
    }
  }

  if (occasion_with_false) {
    ++stats.nof_occasions_with_false;
  }
}

int main(int argc, char** argv)
{
  expected<prach_detector_perf_test_configuration, int> parsed = parse_configuration(argc, argv);
  if (!parsed.has_value()) {
    return parsed.error();
  }
  const prach_detector_perf_test_configuration& cfg = parsed.value();

  std::mt19937 rgen(cfg.seed);

  prach_subcarrier_spacing ra_scs = cfg.short_ra_scs;
  if (is_long_preamble(cfg.format)) {
    ra_scs =
        (cfg.format == prach_format_type::three) ? prach_subcarrier_spacing::kHz5 : prach_subcarrier_spacing::kHz1_25;
  }

  // Monitor all preambles, so that a false detection may be any preamble that is not transmitted.
  prach_detector::configuration config = {.root_sequence_index   = cfg.root_sequence_index,
                                          .format                = cfg.format,
                                          .restricted_set        = restricted_set_config::UNRESTRICTED,
                                          .zero_correlation_zone = cfg.zero_correlation_zone,
                                          .start_preamble_index  = 0,
                                          .nof_preamble_indices  = prach_constants::MAX_NUM_PREAMBLES,
                                          .ra_scs                = ra_scs,
                                          .nof_rx_ports          = cfg.nof_rx_ports,
                                          .slot                  = {}};

  // Create the detector and the generator.
  std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory(cfg.dft_type);
  report_fatal_error_if_not(dft_factory, "Failed to create DFT processor factory.");
  std::shared_ptr<prach_generator_factory> generator_factory = create_prach_generator_factory_sw();
  report_fatal_error_if_not(generator_factory, "Failed to create PRACH generator factory.");
  prach_detector_factory_sw_configuration detector_config;
  detector_config.threshold_scaling =
      (cfg.calibration_target_fa > 0.0F) ? calibration_threshold_scaling : cfg.threshold_scaling;
  std::shared_ptr<prach_detector_factory> detector_factory =
      create_prach_detector_factory_sw(dft_factory, generator_factory, detector_config);
  report_fatal_error_if_not(detector_factory, "Failed to create PRACH detector factory.");

  std::unique_ptr<prach_detector_validator> validator = detector_factory->create_validator();
  report_fatal_error_if_not(validator, "Failed to create PRACH detector validator.");
  error_type<std::string> valid = validator->is_valid(config);
  report_fatal_error_if_not(valid.has_value(), "Invalid PRACH detector configuration: {}.", valid.error());

  std::unique_ptr<prach_detector> detector = detector_factory->create();
  report_fatal_error_if_not(detector, "Failed to create PRACH detector.");
  std::unique_ptr<prach_generator> generator = generator_factory->create();
  report_fatal_error_if_not(generator, "Failed to create PRACH generator.");

  // Generate every preamble with unit power per resource element.
  std::vector<std::vector<cf_t>> sequences(prach_constants::MAX_NUM_PREAMBLES);
  for (unsigned i_preamble = 0; i_preamble != prach_constants::MAX_NUM_PREAMBLES; ++i_preamble) {
    span<const cf_t> sequence = generator->generate({.format                = cfg.format,
                                                     .root_sequence_index   = cfg.root_sequence_index,
                                                     .preamble_index        = i_preamble,
                                                     .restricted_set        = restricted_set_config::UNRESTRICTED,
                                                     .zero_correlation_zone = cfg.zero_correlation_zone});
    float            power =
        std::accumulate(
            sequence.begin(), sequence.end(), 0.0F, [](float acc, cf_t value) { return acc + std::norm(value); }) /
        static_cast<float>(sequence.size());
    float scaling = 1.0F / std::sqrt(power);
    sequences[i_preamble].resize(sequence.size());
    std::transform(sequence.begin(), sequence.end(), sequences[i_preamble].begin(), [scaling](cf_t value) {
      return value * scaling;
    });
  }

  // Preambles sharing a root sequence, as the detector searches them (TS38.211 Section 6.3.3.1).
  unsigned L_ra = sequences.front().size();
  unsigned N_cs = prach_cyclic_shifts_get(ra_scs, restricted_set_config::UNRESTRICTED, cfg.zero_correlation_zone);
  root_sequence_layout layout = {.nof_shifts =
                                     (N_cs == 0) ? 1U : std::min(prach_constants::MAX_NUM_PREAMBLES, L_ra / N_cs)};

  std::unique_ptr<prach_buffer> buffer = is_long_preamble(cfg.format)
                                             ? create_prach_buffer_long(cfg.nof_rx_ports, 1)
                                             : create_prach_buffer_short(cfg.nof_rx_ports, 1, 1);
  report_fatal_error_if_not(buffer, "Failed to create PRACH buffer.");

  unsigned nof_symbols = is_long_preamble(cfg.format)
                             ? get_prach_preamble_long_info(cfg.format).nof_symbols
                             : get_prach_preamble_short_info(cfg.format, ra_scs, false).nof_symbols;
  auto     ra_scs_Hz   = static_cast<double>(ra_scs_to_Hz(ra_scs));

  complex_normal_distribution<cf_t>      noise_dist;
  std::uniform_real_distribution<float>  phase_dist(-static_cast<float>(M_PI), static_cast<float>(M_PI));
  std::uniform_real_distribution<double> delay_dist(0.0, std::chrono::duration<double>(cfg.max_delay).count());
  std::uniform_real_distribution<float>  power_dist(-cfg.power_range_dB, 0.0F);
  std::bernoulli_distribution            offset_sign_dist(0.5);

  std::optional<frequency_offset_emulator> offset_emulator;
  if (cfg.doppler_Hz > 0.0) {
    offset_emulator.emplace(*dft_factory, L_ra);
  }

  if (cfg.calibration_target_fa > 0.0F) {
    // Collect the largest detection metric of each noise-only occasion, relative to the unscaled threshold. The noise
    // power does not matter because the detection metric is normalized to the noise.
    std::vector<float> max_metrics;
    max_metrics.reserve(cfg.nof_repetitions);
    for (uint64_t i_rep = 0; i_rep != cfg.nof_repetitions; ++i_rep) {
      generate_occasion(
          *buffer, sequences, {}, {}, {}, {}, nullptr, nof_symbols, ra_scs_Hz, 1.0F, rgen, noise_dist, phase_dist);
      prach_detection_result result     = detector->detect(*buffer, config);
      float                  max_metric = 0.0F;
      for (const prach_detection_result::preamble_indication& indication : result.preambles) {
        max_metric = std::max(max_metric, indication.detection_metric * calibration_threshold_scaling);
      }
      max_metrics.push_back(max_metric);
    }

    // The threshold scaling is the quantile of the largest metric that the target probability of false alarm leaves
    // above it.
    auto nof_above =
        std::min(static_cast<uint64_t>(cfg.calibration_target_fa * static_cast<float>(cfg.nof_repetitions)),
                 cfg.nof_repetitions - 1);
    std::nth_element(max_metrics.begin(), max_metrics.begin() + nof_above, max_metrics.end(), std::greater<>());
    fmt::print("Configuration: {}\n", config);
    fmt::print("Repetitions: {}; Target probability of false alarm: {}; Threshold scaling: {:.4f}\n",
               cfg.nof_repetitions,
               cfg.calibration_target_fa,
               max_metrics[nof_above]);
    if (nof_above < 10) {
      fmt::print("Warning: fewer than 10 occasions above the threshold, increase the number of repetitions.\n");
    }
    return 0;
  }

  fmt::print("Configuration: {}; N_cs={}; Preamble indices: [0, {}); Power range: {:.1f} dB; Max. delay: {:.2f} us; "
             "Doppler: +/-{:.1f} Hz; TA tolerance: {:.2f} us; Power tolerance: {:.1f} dB; Repetitions: {}\n\n",
             config,
             N_cs,
             cfg.nof_preamble_indices,
             cfg.power_range_dB,
             cfg.max_delay.count(),
             cfg.doppler_Hz,
             cfg.ta_tolerance.count(),
             cfg.power_tolerance_dB,
             cfg.nof_repetitions);
  fmt::print("{:>8} {:>9} {:>9} {:>8} {:>8} {:>8} {:>9} {:>8} {:>10} {:>10} {:>9} {:>11} {:>10}\n",
             "Noise_dB",
             "Preambles",
             "Pd_coarse",
             "Pd_fine",
             "Pfa",
             "P_fd",
             "false/occ",
             "FDR",
             "false_next",
             "false_prev",
             "TA_rms_us",
             "Pwr_bias_dB",
             "Pwr_rms_dB");

  std::vector<unsigned> all_indices(cfg.nof_preamble_indices);
  std::vector<double>   delays_s;
  std::vector<float>    amplitudes;
  // Frequency offset of each preamble in subcarriers, empty without Doppler.
  std::vector<double> frequency_offsets;

  for (float noise_level_dB : cfg.list_noise_level_dB) {
    float noise_std = std::sqrt(std::pow(10.0F, noise_level_dB / 10.0F));

    // The probability of false alarm does not depend on the number of preambles.
    uint64_t nof_false_alarm_occasions = 0;
    for (uint64_t i_rep = 0; i_rep != cfg.nof_repetitions; ++i_rep) {
      generate_occasion(
          *buffer, sequences, {}, {}, {}, {}, nullptr, nof_symbols, ra_scs_Hz, noise_std, rgen, noise_dist, phase_dist);
      if (!detector->detect(*buffer, config).preambles.empty()) {
        ++nof_false_alarm_occasions;
      }
    }

    for (unsigned nof_preambles : cfg.list_nof_preambles) {
      delays_s.resize(nof_preambles);
      amplitudes.resize(nof_preambles);

      point_statistics stats;
      for (uint64_t i_rep = 0; i_rep != cfg.nof_repetitions; ++i_rep) {
        // Draw distinct preamble indices, so that the results do not include collisions.
        std::iota(all_indices.begin(), all_indices.end(), 0);
        std::shuffle(all_indices.begin(), all_indices.end(), rgen);
        span<const unsigned> preamble_indices = span<const unsigned>(all_indices).first(nof_preambles);
        std::generate(delays_s.begin(), delays_s.end(), [&]() { return delay_dist(rgen); });
        std::generate(
            amplitudes.begin(), amplitudes.end(), [&]() { return std::pow(10.0F, power_dist(rgen) / 20.0F); });
        if (offset_emulator.has_value()) {
          frequency_offsets.resize(nof_preambles);
          std::generate(frequency_offsets.begin(), frequency_offsets.end(), [&]() {
            return (offset_sign_dist(rgen) ? cfg.doppler_Hz : -cfg.doppler_Hz) / ra_scs_Hz;
          });
        }

        generate_occasion(*buffer,
                          sequences,
                          preamble_indices,
                          amplitudes,
                          delays_s,
                          frequency_offsets,
                          offset_emulator.has_value() ? &offset_emulator.value() : nullptr,
                          nof_symbols,
                          ra_scs_Hz,
                          noise_std,
                          rgen,
                          noise_dist,
                          phase_dist);
        evaluate_occasion(stats,
                          layout,
                          cfg.ta_tolerance,
                          cfg.power_tolerance_dB,
                          preamble_indices,
                          amplitudes,
                          delays_s,
                          detector->detect(*buffer, config));
      }

      auto ratio = [](uint64_t num, uint64_t den) {
        return (den == 0) ? std::numeric_limits<double>::quiet_NaN()
                          : static_cast<double>(num) / static_cast<double>(den);
      };
      auto nof_coarse = static_cast<double>(std::max<uint64_t>(1, stats.nof_detected_coarse));
      fmt::print(
          "{:>8.1f} {:>9} {:>9.4f} {:>8.4f} {:>8.4f} {:>8.4f} {:>9.4f} {:>8.4f} {:>10} {:>10} {:>9.3f} {:>11.2f} "
          "{:>10.2f}\n",
          noise_level_dB,
          nof_preambles,
          ratio(stats.nof_detected_coarse, stats.nof_transmitted),
          ratio(stats.nof_detected_fine, stats.nof_transmitted),
          ratio(nof_false_alarm_occasions, cfg.nof_repetitions),
          ratio(stats.nof_occasions_with_false, cfg.nof_repetitions),
          ratio(stats.nof_false, cfg.nof_repetitions),
          ratio(stats.nof_false, stats.nof_detections),
          stats.nof_false_next,
          stats.nof_false_prev,
          std::sqrt(stats.sum_ta_error_sq_s / nof_coarse) * 1e6,
          stats.sum_power_error_dB / nof_coarse,
          std::sqrt(stats.sum_power_error_sq_dB / nof_coarse));

      if (cfg.verbose) {
        fmt::print("Probability of detection per preamble index:\n");
        for (unsigned i_preamble = 0; i_preamble != prach_constants::MAX_NUM_PREAMBLES; ++i_preamble) {
          if (stats.nof_transmitted_per_index[i_preamble] == 0) {
            continue;
          }
          fmt::print("  {:2d}: {:.4f}\n",
                     i_preamble,
                     ratio(stats.nof_detected_per_index[i_preamble], stats.nof_transmitted_per_index[i_preamble]));
        }
      }
    }
  }

  fmt::print(
      "\nPd_coarse: transmitted preambles detected with the right index.\n"
      "Pd_fine: transmitted preambles detected with the right index, and time advance and power errors within the "
      "tolerances.\n"
      "Pfa: noise-only occasions with at least one detection.\n"
      "P_fd: occasions carrying preambles with at least one detection of a preamble not transmitted.\n"
      "false/occ: detections of preambles not transmitted, per occasion. FDR: their share of all detections.\n"
      "false_next / false_prev: false detections whose cyclic shift follows / precedes the one of a transmitted "
      "preamble in the same root sequence.\n"
      "TA_rms_us, Pwr_bias_dB, Pwr_rms_dB: time advance and power errors of the coarse detections.\n");

  return 0;
}
