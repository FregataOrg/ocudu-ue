// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief PRACH detector performance with several UEs transmitting in the same occasion.
///
/// Each occasion carries a number of preambles with distinct indices, random delays, random carrier frequency offsets,
/// random phases and a configurable SNR spread, plus AWGN. The benchmark reports the probability of detection of the
/// transmitted preambles and the false detections, that is, detected preambles that were not transmitted.
///
/// In calibration mode, the benchmark only generates noise and reports the factor by which the detection threshold of
/// the configuration must be scaled to reach a target false alarm probability per occasion.

#include "ocudu/phy/generic_functions/generic_functions_factories.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/phy/upper/channel_processors/prach/factories.h"
#include "ocudu/phy/upper/channel_processors/prach/formatters.h"
#include "ocudu/ran/prach/prach_cyclic_shifts.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/math/complex_normal_random.h"
#include "ocudu/support/math/math_utils.h"
#include <algorithm>
#include <functional>
#include <getopt.h>
#include <limits>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace ocudu;

// General test configuration parameters.
static unsigned                 nof_occasions         = 1000;
static std::vector<unsigned>    list_nof_ues          = {0, 1, 2, 4, 8};
static std::vector<float>       list_snr_dB           = {-20, -15, -10, 0, 10, 20};
static prach_format_type        format                = prach_format_type::zero;
static std::vector<unsigned>    list_zcz              = {1};
static unsigned                 nof_rx_ports          = 1;
static unsigned                 root_sequence_index   = 0;
static unsigned                 nof_preamble_indices  = 64;
static float                    max_delay_us          = 1.0F;
static float                    max_delay_fraction    = 0.0F;
static float                    max_cfo_Hz            = 0.0F;
static float                    power_spread_dB       = 0.0F;
static float                    ta_tolerance_us       = 1.04F;
static unsigned                 seed                  = 0;
static float                    calibration_target_fa = 0.0F;
static prach_subcarrier_spacing ra_scs_override       = prach_subcarrier_spacing::invalid;

// Global pseudo-random generator.
static std::mt19937 rgen;
// Pseudo-random generator of the carrier frequency offsets, separate so that the offsets do not change the other random
// realizations.
static std::mt19937 cfo_rgen;

static void usage(const char* prog)
{
  fmt::print(
      "Usage: {} [-R occasions] [-N UEs] [-s SNRs] [-f format] [-z ZCZ] [-p ports] [-r root] [-P preambles] "
      "[-d max delay] [-W max delay fraction] [-F max CFO] [-D power spread] [-T TA tolerance] [-S seed] [-a RA SCS] "
      "[-C target FA]\n",
      prog);
  fmt::print("\t-R Number of PRACH occasions per point [Default {}]\n", nof_occasions);
  fmt::print("\t-N Comma-separated list of UEs transmitting in each occasion [Default {}]\n",
             fmt::join(list_nof_ues, ","));
  fmt::print("\t-s Comma-separated list of SNRs per UE, in dB per resource element [Default {}]\n",
             fmt::join(list_snr_dB, ","));
  fmt::print("\t-f PRACH format [Default {}]\n", to_string(format));
  fmt::print("\t-z Comma-separated list of Zero Correlation Zone configuration indices, or \"all\" [Default {}]\n",
             fmt::join(list_zcz, ","));
  fmt::print("\t-p Number of receive ports [Default {}]\n", nof_rx_ports);
  fmt::print("\t-r Root sequence index [Default {}]\n", root_sequence_index);
  fmt::print("\t-P Number of preamble indices the UEs choose from, starting at 0 [Default {}]\n", nof_preamble_indices);
  fmt::print("\t-d Maximum UE delay in microseconds, drawn uniformly from zero [Default {}]\n", max_delay_us);
  fmt::print(
      "\t-W Maximum UE delay as a fraction of the largest delay the configuration supports, that is, the cyclic\n"
      "\t   shift or the cyclic prefix, whichever is shorter. Overrides -d when larger than zero [Default {}]\n",
      max_delay_fraction);
  fmt::print("\t-F Maximum UE carrier frequency offset in hertz, drawn uniformly from [-F, F] [Default {}]\n",
             max_cfo_Hz);
  fmt::print("\t-D UE power spread in dB, drawn uniformly around the SNR [Default {}]\n", power_spread_dB);
  fmt::print("\t-T Time advance tolerance for a correct detection in microseconds [Default {}]\n", ta_tolerance_us);
  fmt::print("\t-S Random generator seed [Default {}]\n", seed);
  fmt::print("\t-a Random access subcarrier spacing in kHz [Default depends on the format]\n");
  fmt::print(
      "\t-C Calibration mode: report the threshold scaling for the given false alarm probability per occasion\n");
  fmt::print("\t-h Show this message\n");
}

// Parses a comma-separated list of numbers.
template <typename T>
static std::vector<T> parse_list(const char* arg)
{
  std::vector<T>    values;
  std::stringstream stream(arg);
  std::string       item;
  while (std::getline(stream, item, ',')) {
    values.push_back(static_cast<T>(std::stof(item)));
  }
  return values;
}

static int parse_args(int argc, char** argv)
{
  int opt = 0;
  while ((opt = getopt(argc, argv, "R:N:s:f:z:p:r:P:d:W:F:D:T:S:a:C:h")) != -1) {
    switch (opt) {
      case 'R':
        nof_occasions = std::strtol(optarg, nullptr, 10);
        break;
      case 'N':
        list_nof_ues = parse_list<unsigned>(optarg);
        break;
      case 's':
        list_snr_dB = parse_list<float>(optarg);
        break;
      case 'f':
        format = to_prach_format_type(optarg);
        break;
      case 'z':
        if (std::string(optarg) == "all") {
          list_zcz.resize(16);
          std::iota(list_zcz.begin(), list_zcz.end(), 0);
        } else {
          list_zcz = parse_list<unsigned>(optarg);
        }
        break;
      case 'p':
        nof_rx_ports = std::strtol(optarg, nullptr, 10);
        break;
      case 'r':
        root_sequence_index = std::strtol(optarg, nullptr, 10);
        break;
      case 'P':
        nof_preamble_indices = std::strtol(optarg, nullptr, 10);
        break;
      case 'd':
        max_delay_us = std::strtof(optarg, nullptr);
        break;
      case 'W':
        max_delay_fraction = std::strtof(optarg, nullptr);
        break;
      case 'F':
        max_cfo_Hz = std::strtof(optarg, nullptr);
        break;
      case 'D':
        power_spread_dB = std::strtof(optarg, nullptr);
        break;
      case 'T':
        ta_tolerance_us = std::strtof(optarg, nullptr);
        break;
      case 'S':
        seed = std::strtol(optarg, nullptr, 10);
        break;
      case 'a':
        ra_scs_override = to_ra_subcarrier_spacing(optarg);
        break;
      case 'C':
        calibration_target_fa = std::strtof(optarg, nullptr);
        break;
      case 'h':
      default:
        usage(argv[0]);
        std::exit(0);
    }
  }

  return 0;
}

namespace {

/// Preamble transmitted by one UE in an occasion.
struct ue_transmission {
  /// Preamble index.
  unsigned preamble_index;
  /// Propagation delay in seconds.
  double delay_s;
  /// Carrier frequency offset in hertz.
  double cfo_Hz;
  /// Linear amplitude of the preamble relative to the noise.
  float amplitude;
};

/// Statistics accumulated over all the occasions of a simulation point.
struct point_statistics {
  /// Number of transmitted preambles.
  unsigned nof_transmitted = 0;
  /// Transmitted preambles detected with the right index.
  unsigned nof_detected_index = 0;
  /// Transmitted preambles detected with the right index and a time advance within the tolerance.
  unsigned nof_detected = 0;
  /// Total number of detections.
  unsigned nof_detections = 0;
  /// Detections of preambles that were not transmitted.
  unsigned nof_false = 0;
  /// False detections one index above a transmitted preamble.
  unsigned nof_false_next = 0;
  /// False detections one index below a transmitted preamble.
  unsigned nof_false_prev = 0;
  /// Occasions with at least one false detection.
  unsigned nof_occasions_with_false = 0;
  /// Sum of the squared time advance errors of the detected preambles, in squared microseconds.
  double sum_ta_error_sq_us = 0.0;
};

} // namespace

// Returns the random access subcarrier spacing of a PRACH format.
static prach_subcarrier_spacing get_ra_scs(prach_format_type fmt)
{
  if (fmt == prach_format_type::three) {
    return prach_subcarrier_spacing::kHz5;
  }
  if (is_long_preamble(fmt)) {
    return prach_subcarrier_spacing::kHz1_25;
  }
  return prach_subcarrier_spacing::kHz30;
}

// Writes the received signal of one occasion: the sum of the UE preambles plus AWGN with unit variance per resource
// element.
static void generate_occasion(prach_buffer&                        buffer,
                              prach_generator&                     generator,
                              dft_processor&                       idft,
                              dft_processor&                       dft,
                              span<const ue_transmission>          transmissions,
                              const prach_detector::configuration& config,
                              const prach_preamble_information&    preamble_info)
{
  unsigned L_ra =
      is_long_preamble(config.format) ? prach_constants::LONG_SEQUENCE_LENGTH : prach_constants::SHORT_SEQUENCE_LENGTH;
  unsigned half        = L_ra / 2;
  unsigned nof_symbols = preamble_info.nof_symbols;
  double   ra_scs_Hz   = ra_scs_to_Hz(preamble_info.scs);
  unsigned dft_size    = dft.get_size();

  std::vector<cf_t> received(L_ra * nof_symbols * config.nof_rx_ports, cf_t());
  std::vector<cf_t> ue_signal(L_ra * nof_symbols);

  std::uniform_real_distribution<float> phase_dist(0.0F, 2.0F * static_cast<float>(M_PI));
  for (const ue_transmission& tx : transmissions) {
    prach_generator::configuration generator_config;
    generator_config.format                = config.format;
    generator_config.root_sequence_index   = config.root_sequence_index;
    generator_config.preamble_index        = tx.preamble_index;
    generator_config.restricted_set        = config.restricted_set;
    generator_config.zero_correlation_zone = config.zero_correlation_zone;
    span<const cf_t> sequence              = generator.generate(generator_config);

    // The generator output has a power of L_ra per resource element.
    float scaling = tx.amplitude / std::sqrt(static_cast<float>(L_ra));

    // The sequence maps onto the subcarriers -half, ..., half, so a delay is a linear phase ramp around the central
    // subcarrier.
    for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
      double freq_Hz = (static_cast<double>(i_re) - static_cast<double>(half)) * ra_scs_Hz;
      cf_t   sample  = sequence[i_re] * std::polar(scaling, -static_cast<float>(2.0 * M_PI * freq_Hz * tx.delay_s));
      for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
        ue_signal[i_symbol * L_ra + i_re] = sample;
      }
    }

    // A frequency offset rotates the time-domain signal, which spreads each subcarrier over its neighbours. Each symbol
    // also starts with a different phase, given by the time elapsed since the start of the preamble.
    if (tx.cfo_Hz != 0.0) {
      span<cf_t> time_domain = idft.get_input();
      std::fill(time_domain.begin(), time_domain.end(), cf_t());
      for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
        time_domain[(i_re + dft_size - half) % dft_size] = ue_signal[i_re];
      }
      span<const cf_t> time_signal = idft.run();
      span<cf_t>       rotated     = dft.get_input();
      for (unsigned i_sample = 0; i_sample != dft_size; ++i_sample) {
        double phase = 2.0 * M_PI * tx.cfo_Hz * static_cast<double>(i_sample) / (ra_scs_Hz * dft_size);
        rotated[i_sample] =
            time_signal[i_sample] * std::polar(1.0F / static_cast<float>(dft_size), static_cast<float>(phase));
      }
      span<const cf_t> freq_signal   = dft.run();
      double           cp_duration_s = preamble_info.cp_length.to_seconds();
      for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
        double symbol_start_s = cp_duration_s + static_cast<double>(i_symbol) / ra_scs_Hz;
        cf_t   symbol_phase   = std::polar(1.0F, static_cast<float>(2.0 * M_PI * tx.cfo_Hz * symbol_start_s));
        for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
          ue_signal[i_symbol * L_ra + i_re] = freq_signal[(i_re + dft_size - half) % dft_size] * symbol_phase;
        }
      }
    }

    for (unsigned i_port = 0; i_port != config.nof_rx_ports; ++i_port) {
      // Each port sees an independent random phase.
      cf_t port_rotation = std::polar(1.0F, phase_dist(rgen));
      for (unsigned i_sample = 0, i_end = L_ra * nof_symbols; i_sample != i_end; ++i_sample) {
        received[i_port * i_end + i_sample] += ue_signal[i_sample] * port_rotation;
      }
    }
  }

  complex_normal_distribution<cf_t> noise_dist(cf_t(0, 0), 1.0F);
  for (unsigned i_port = 0; i_port != config.nof_rx_ports; ++i_port) {
    for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
      span<cbf16_t> symbol = buffer.get_symbol(i_port, 0, 0, i_symbol);
      for (unsigned i_re = 0; i_re != L_ra; ++i_re) {
        symbol[i_re] = to_cbf16(received[(i_port * nof_symbols + i_symbol) * L_ra + i_re] + noise_dist(rgen));
      }
    }
  }
}

// Accumulates the detection statistics of one occasion.
static void evaluate_occasion(point_statistics&             stats,
                              span<const ue_transmission>   transmissions,
                              const prach_detection_result& result)
{
  auto find_tx = [&transmissions](unsigned preamble_index) {
    return std::find_if(transmissions.begin(), transmissions.end(), [preamble_index](const ue_transmission& tx) {
      return tx.preamble_index == preamble_index;
    });
  };

  stats.nof_transmitted += transmissions.size();
  stats.nof_detections += result.preambles.size();

  bool occasion_with_false = false;
  for (const prach_detection_result::preamble_indication& detection : result.preambles) {
    auto tx = find_tx(detection.preamble_index);
    if (tx != transmissions.end()) {
      ++stats.nof_detected_index;
      double ta_error_us = (detection.time_advance.to_seconds() - tx->delay_s) * 1e6;
      stats.sum_ta_error_sq_us += ta_error_us * ta_error_us;
      if (std::abs(ta_error_us) <= ta_tolerance_us) {
        ++stats.nof_detected;
      }
      continue;
    }

    ++stats.nof_false;
    occasion_with_false = true;
    if ((detection.preamble_index > 0) && (find_tx(detection.preamble_index - 1) != transmissions.end())) {
      ++stats.nof_false_next;
    } else if (find_tx(detection.preamble_index + 1) != transmissions.end()) {
      ++stats.nof_false_prev;
    }
  }

  if (occasion_with_false) {
    ++stats.nof_occasions_with_false;
  }
}

int main(int argc, char** argv)
{
  int ret = parse_args(argc, argv);
  if (ret < 0) {
    return ret;
  }
  rgen.seed(seed);
  cfo_rgen.seed(seed + 1);

  std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory();
  report_fatal_error_if_not(dft_factory, "Failed to create DFT processor factory.");
  std::shared_ptr<prach_generator_factory> generator_factory = create_prach_generator_factory_sw();
  report_fatal_error_if_not(generator_factory, "Failed to create PRACH generator factory.");
  // In calibration mode, a negligible threshold makes the detector report the metric of every window.
  static constexpr float                  calibration_threshold_scaling = 1e-6F;
  prach_detector_factory_sw_configuration detector_factory_config;
  if (calibration_target_fa > 0) {
    detector_factory_config.threshold_scaling = calibration_threshold_scaling;
  }
  std::shared_ptr<prach_detector_factory> detector_factory =
      create_prach_detector_factory_sw(dft_factory, generator_factory, detector_factory_config);
  report_fatal_error_if_not(detector_factory, "Failed to create PRACH detector factory.");

  std::unique_ptr<prach_detector>           detector  = detector_factory->create();
  std::unique_ptr<prach_detector_validator> validator = detector_factory->create_validator();
  std::unique_ptr<prach_generator>          generator = generator_factory->create();

  report_fatal_error_if_not(nof_preamble_indices <= prach_constants::MAX_NUM_PREAMBLES,
                            "The number of preamble indices (i.e., {}) exceeds {}.",
                            nof_preamble_indices,
                            prach_constants::MAX_NUM_PREAMBLES);
  for (unsigned nof_ues : list_nof_ues) {
    report_fatal_error_if_not(nof_ues <= nof_preamble_indices,
                              "The number of UEs (i.e., {}) exceeds the number of preamble indices (i.e., {}).",
                              nof_ues,
                              nof_preamble_indices);
  }

  prach_subcarrier_spacing ra_scs =
      (ra_scs_override != prach_subcarrier_spacing::invalid) ? ra_scs_override : get_ra_scs(format);
  prach_preamble_information preamble_info = is_long_preamble(format)
                                                 ? get_prach_preamble_long_info(format)
                                                 : get_prach_preamble_short_info(format, ra_scs, false);
  unsigned                   L_ra =
      is_long_preamble(format) ? prach_constants::LONG_SEQUENCE_LENGTH : prach_constants::SHORT_SEQUENCE_LENGTH;
  double ra_scs_Hz = ra_scs_to_Hz(preamble_info.scs);

  std::unique_ptr<prach_buffer> buffer = is_long_preamble(format) ? create_prach_buffer_long(nof_rx_ports, 1)
                                                                  : create_prach_buffer_short(nof_rx_ports, 1, 1);
  report_fatal_error_if_not(buffer, "Failed to create PRACH buffer.");

  // DFT processors that model the carrier frequency offset in the time domain.
  unsigned                       cfo_dft_size = is_long_preamble(format) ? 1024 : 256;
  std::unique_ptr<dft_processor> idft         = dft_factory->create({cfo_dft_size, dft_processor::direction::INVERSE});
  std::unique_ptr<dft_processor> dft          = dft_factory->create({cfo_dft_size, dft_processor::direction::DIRECT});
  report_fatal_error_if_not(idft && dft, "Failed to create DFT processors.");

  if (calibration_target_fa == 0) {
    fmt::print("{:>4} {:>4} {:>7} {:>8} {:>8} {:>10} {:>8} {:>10} {:>9} {:>9} {:>10}\n",
               "ZCZ",
               "UEs",
               "SNR_dB",
               "Pd",
               "Pd_idx",
               "false/occ",
               "FDR",
               "P_occ_fa",
               "false_r+1",
               "false_r-1",
               "TA_rms_us");
  }

  for (unsigned zero_correlation_zone : list_zcz) {
    prach_detector::configuration config;
    config.root_sequence_index   = root_sequence_index;
    config.format                = format;
    config.restricted_set        = restricted_set_config::UNRESTRICTED;
    config.zero_correlation_zone = zero_correlation_zone;
    config.start_preamble_index  = 0;
    config.nof_preamble_indices  = prach_constants::MAX_NUM_PREAMBLES;
    config.ra_scs                = ra_scs;
    config.nof_rx_ports          = nof_rx_ports;
    config.slot                  = slot_point(0, 0, 0);
    if (!validator->is_valid(config)) {
      fmt::print("# Skipping unsupported configuration {}.\n", config);
      continue;
    }

    if (calibration_target_fa > 0) {
      // Collect the largest normalized detection metric of each noise-only occasion.
      std::vector<float> max_metrics;
      for (unsigned i_occasion = 0; i_occasion != nof_occasions; ++i_occasion) {
        generate_occasion(*buffer, *generator, *idft, *dft, {}, config, preamble_info);
        prach_detection_result result     = detector->detect(*buffer, config);
        float                  max_metric = 0.0F;
        for (const prach_detection_result::preamble_indication& detection : result.preambles) {
          max_metric = std::max(max_metric, detection.detection_metric);
        }
        max_metrics.push_back(max_metric);
      }

      // The threshold scaling is the quantile of the largest metric that the target false alarm probability leaves
      // above.
      auto nof_above =
          std::min(static_cast<std::size_t>(calibration_target_fa * nof_occasions), max_metrics.size() - 1);
      std::nth_element(max_metrics.begin(), max_metrics.begin() + nof_above, max_metrics.end(), std::greater<>());
      fmt::print("{}; occasions={}; target_fa={}; threshold_scaling={:.4f}\n",
                 config,
                 nof_occasions,
                 calibration_target_fa,
                 max_metrics[nof_above] * calibration_threshold_scaling);
      continue;
    }

    // The largest delay the configuration supports is the cyclic shift, or the cyclic prefix if it is shorter.
    unsigned N_cs     = prach_cyclic_shifts_get(config.ra_scs, config.restricted_set, config.zero_correlation_zone);
    auto     cp_prach = static_cast<unsigned>(std::floor(preamble_info.cp_length.to_seconds() * L_ra * ra_scs_Hz));
    unsigned max_supported_delay   = (N_cs == 0) ? cp_prach : std::min(N_cs, cp_prach);
    double   max_supported_delay_s = static_cast<double>(max_supported_delay) / (L_ra * ra_scs_Hz);
    double   max_delay_s = (max_delay_fraction > 0) ? max_delay_fraction * max_supported_delay_s : max_delay_us * 1e-6;
    fmt::print("# {}; N_cs={}; supported delay={:.2f}us; UE delay=[0, {:.2f}]us; CFO=[-{}, {}]Hz; power_spread={}dB; "
               "TA tolerance={}us; preambles=[0, {}); occasions={}\n",
               config,
               N_cs,
               max_supported_delay_s * 1e6,
               max_delay_s * 1e6,
               max_cfo_Hz,
               max_cfo_Hz,
               power_spread_dB,
               ta_tolerance_us,
               nof_preamble_indices,
               nof_occasions);

    std::vector<unsigned>                  indices(nof_preamble_indices);
    std::uniform_real_distribution<double> delay_dist(0.0, max_delay_s);
    std::uniform_real_distribution<double> cfo_dist(-max_cfo_Hz, max_cfo_Hz);
    std::uniform_real_distribution<float>  spread_dist(-power_spread_dB / 2, power_spread_dB / 2);
    std::vector<ue_transmission>           transmissions;

    for (unsigned nof_ues : list_nof_ues) {
      for (float snr_dB : list_snr_dB) {
        point_statistics stats;
        for (unsigned i_occasion = 0; i_occasion != nof_occasions; ++i_occasion) {
          // Draw distinct preamble indices, so that the results do not include collisions between UEs.
          std::iota(indices.begin(), indices.end(), 0);
          std::shuffle(indices.begin(), indices.end(), rgen);

          transmissions.clear();
          for (unsigned i_ue = 0; i_ue != nof_ues; ++i_ue) {
            float ue_snr_dB = snr_dB + ((power_spread_dB > 0) ? spread_dist(rgen) : 0.0F);
            transmissions.push_back({.preamble_index = indices[i_ue],
                                     .delay_s        = delay_dist(rgen),
                                     .cfo_Hz         = (max_cfo_Hz > 0) ? cfo_dist(cfo_rgen) : 0.0,
                                     .amplitude      = std::sqrt(convert_dB_to_power(ue_snr_dB))});
          }

          generate_occasion(*buffer, *generator, *idft, *dft, transmissions, config, preamble_info);
          prach_detection_result result = detector->detect(*buffer, config);
          evaluate_occasion(stats, transmissions, result);
        }

        auto ratio = [](unsigned num, unsigned den) {
          return (den == 0) ? std::numeric_limits<double>::quiet_NaN()
                            : static_cast<double>(num) / static_cast<double>(den);
        };
        fmt::print("{:>4} {:>4} {:>7.1f} {:>8.4f} {:>8.4f} {:>10.4f} {:>8.4f} {:>10.4f} {:>9} {:>9} {:>10.3f}\n",
                   zero_correlation_zone,
                   nof_ues,
                   snr_dB,
                   ratio(stats.nof_detected, stats.nof_transmitted),
                   ratio(stats.nof_detected_index, stats.nof_transmitted),
                   ratio(stats.nof_false, nof_occasions),
                   ratio(stats.nof_false, stats.nof_detections),
                   ratio(stats.nof_occasions_with_false, nof_occasions),
                   stats.nof_false_next,
                   stats.nof_false_prev,
                   std::sqrt(stats.sum_ta_error_sq_us / std::max(1U, stats.nof_detected_index)));
      }
    }
  }

  if (calibration_target_fa > 0) {
    return 0;
  }

  fmt::print("\nPd: transmitted preambles detected with the right index and |TA error| <= tolerance.\n"
             "Pd_idx: transmitted preambles detected with the right index, any TA.\n"
             "false/occ: detections of preambles not transmitted, per occasion. FDR: false / all detections.\n"
             "P_occ_fa: share of occasions with at least one false detection.\n"
             "false_r+1 / false_r-1: false detections one index above / below a transmitted preamble.\n");

  return 0;
}
