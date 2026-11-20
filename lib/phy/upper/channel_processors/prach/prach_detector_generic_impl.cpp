// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "prach_detector_generic_impl.h"
#include "prach_detector_generic_thresholds.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/interval.h"
#include "ocudu/ocuduvec/accumulate.h"
#include "ocudu/ocuduvec/add.h"
#include "ocudu/ocuduvec/compare.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/dot_prod.h"
#include "ocudu/ocuduvec/modulus_square.h"
#include "ocudu/ocuduvec/prod.h"
#include "ocudu/ocuduvec/sc_prod.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_detector_phy_validator.h"
#include "ocudu/ran/prach/prach_cyclic_shifts.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/math/math_utils.h"
#include <algorithm>
#include <limits>

using namespace ocudu;

error_type<std::string> prach_detector_validator_impl::is_valid(const prach_detector::configuration& config) const
{
  return validate_prach_detector_phy(config.format, config.ra_scs, config.zero_correlation_zone, config.nof_rx_ports);
}

prach_detector_generic_impl::prach_detector_generic_impl(std::unique_ptr<dft_processor>   idft_long_,
                                                         std::unique_ptr<dft_processor>   idft_short_,
                                                         std::unique_ptr<prach_generator> generator_,
                                                         float                            th_scaling,
                                                         bool                             short_win) :
  threshold_scaling(th_scaling),
  short_window(short_win),
  mod_square_storage(),
  idft_long(std::move(idft_long_)),
  idft_short(std::move(idft_short_)),
  generator(std::move(generator_))
{
  static constexpr interval<unsigned, true> idft_long_sz_range(prach_constants::LONG_SEQUENCE_LENGTH, MAX_IDFT_SIZE);
  static constexpr interval<unsigned, true> idft_short_sz_range(prach_constants::SHORT_SEQUENCE_LENGTH, MAX_IDFT_SIZE);

  // Verify IDFT for long preambles.
  ocudu_assert(idft_long, "Invalid IDFT processor.");
  ocudu_assert(idft_long->get_direction() == dft_processor::direction::INVERSE, "Expected IDFT.");
  ocudu_assert(idft_long_sz_range.contains(idft_long->get_size()),
               "IDFT size for long preambles (i.e., {}) must be in range {}.",
               idft_long->get_size(),
               idft_long_sz_range);

  // Verify IDFT for short preambles.
  ocudu_assert(idft_short, "Invalid IDFT processor.");
  ocudu_assert(idft_short->get_direction() == dft_processor::direction::INVERSE, "Expected IDFT.");
  ocudu_assert(idft_short_sz_range.contains(idft_short->get_size()),
               "IDFT size for short preambles (i.e., {}) must be in range {}.",
               idft_short->get_size(),
               idft_long_sz_range);

  ocudu_assert(threshold_scaling >= 0,
               "The PRACH threshold scaling factor should be a nonnegative number, given {}.",
               threshold_scaling);
}

prach_detection_result prach_detector_generic_impl::detect(const prach_buffer& input, const configuration& config)
{
  ocudu_assert(config.start_preamble_index + config.nof_preamble_indices <= prach_constants::MAX_NUM_PREAMBLES,
               "The start preamble index (i.e., {}) and the number of preambles to detect (i.e., {}), exceed the "
               "maximum of 64.",
               config.start_preamble_index,
               config.nof_preamble_indices);

  // Get preamble information.
  prach_preamble_information preamble_info;
  if (is_long_preamble(config.format)) {
    preamble_info = get_prach_preamble_long_info(config.format);
  } else {
    preamble_info = get_prach_preamble_short_info(config.format, config.ra_scs, false);
  }

  // Create range of preambles to detect.
  interval<unsigned> preamble_indices(config.start_preamble_index,
                                      config.start_preamble_index + config.nof_preamble_indices);

  // Get cyclic shift.
  unsigned N_cs = prach_cyclic_shifts_get(config.ra_scs, config.restricted_set, config.zero_correlation_zone);
  ocudu_assert(N_cs != PRACH_CYCLIC_SHIFTS_RESERVED, "Reserved cyclic shift.");

  // Get sequence length.
  unsigned L_ra = prach_constants::LONG_SEQUENCE_LENGTH;
  if (is_short_preamble(config.format)) {
    L_ra = prach_constants::SHORT_SEQUENCE_LENGTH;
  }

  // Gets the number of preambles using the same root sequence (i.e., the number of cyclic shifts) and the total
  // number of root sequences needed.
  unsigned nof_shifts    = 1;
  unsigned nof_sequences = 64;
  if (N_cs != 0) {
    nof_shifts    = std::min(prach_constants::MAX_NUM_PREAMBLES, L_ra / N_cs);
    nof_sequences = divide_ceil(64, nof_shifts);
  }

  // Select IDFT processor.
  dft_processor& idft = is_long_preamble(config.format) ? *idft_long : *idft_short;

  // Get DFT size.
  unsigned dft_size = idft.get_size();

  // Deduce sampling rate.
  double sampling_rate_Hz = dft_size * ra_scs_to_Hz(preamble_info.scs);

  // Calculate cyclic prefix duration in seconds.
  double cp_duration = preamble_info.cp_length.to_seconds();

  // Calculate cyclic prefix duration in the same units as Ncs.
  auto cp_prach = static_cast<unsigned>(std::floor(cp_duration * L_ra * ra_scs_to_Hz(preamble_info.scs)));

  // Calculate the window width for each shift and convert it to the correlation sampling rate.
  // TODO(david): setting the maximum window width to be equal to the cyclic prefix (when N_cs is very large), may
  // possibly be too restrictive. Simulations show that the preamble can still be detected even if received with a delay
  // longer than the CP.
  unsigned window_width = std::min(N_cs, cp_prach);
  if (N_cs == 0) {
    window_width = cp_prach;
  }
  // When the window width is equal to the sequence length, reduce it slightly to avoid numerical issues. This happens
  // with PRACH Format C2 (for which cp_prach == L_ra) and N_cs == 0.
  if (window_width == L_ra) {
    window_width -= 20;
  }
  // Length of the window in correlation samples. A peak belongs to the window that contains its interpolated position,
  // so the search covers the whole window plus the samples where the window boundaries fall.
  float window_length = static_cast<float>(window_width * dft_size) / static_cast<float>(L_ra);
  window_width        = static_cast<unsigned>(std::floor(window_length)) + 2;

  // Select window margin and threshold.
  detail::threshold_params th_params;
  th_params.nof_rx_ports          = config.nof_rx_ports;
  th_params.scs                   = config.ra_scs;
  th_params.format                = config.format;
  th_params.zero_correlation_zone = config.zero_correlation_zone;

  // Get detector derived configuration.
  // float    threshold         - detection threshold;
  // bool     combine_symbols   - boolean flag specifying whether the symbols in the preamble are combined together
  //                              (thus ignoring CFO) or not;
  // unsigned window_margin     - number of samples in the detection window guard band.
  auto [threshold, combine_symbols, window_margin_default] = detail::get_threshold_and_margin(th_params);

  ocudu_assert((window_margin_default > 0) && (threshold > 0.0),
               "Window margin and threshold are not selected for the number of ports (i.e., {}) and the preamble "
               "format (i.e., {}).",
               config.nof_rx_ports,
               to_string(config.format));

  // Scale the threshold (scaling factor is 1 by default but it can be configured).
  threshold *= threshold_scaling;

  // Resize the window margin with respect to the iDFT size.
  window_margin_default = window_margin_default * dft_size / L_ra;

  // Calculate maximum delay.
  unsigned max_delay_samples = (N_cs == 0) ? cp_prach : std::min(std::max(N_cs, 1U) - 1U, cp_prach);
  max_delay_samples          = (max_delay_samples * dft_size) / L_ra;

  // Get number of symbols.
  unsigned nof_symbols = preamble_info.nof_symbols;

  unsigned i_td_occasion = 0;
  unsigned i_fd_occasion = 0;

  // Calculate RSSI.
  float rssi = 0.0F;
  for (unsigned i_port = 0; i_port != config.nof_rx_ports; ++i_port) {
    for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
      rssi += ocuduvec::average_power(input.get_symbol(i_port, i_td_occasion, i_fd_occasion, i_symbol));
    }
  }
  rssi /= static_cast<float>(config.nof_rx_ports * nof_symbols);

  // Prepare results.
  prach_detection_result result;
  result.rssi_dB         = convert_power_to_dB(rssi);
  result.time_resolution = phy_time_unit::from_seconds(1.0 / sampling_rate_Hz);
  result.time_advance_max =
      phy_time_unit::from_seconds(static_cast<double>(max_delay_samples) * 0.8 / sampling_rate_Hz);
  result.preambles.clear();

  // Early stop if the RSSI is zero.
  if (!std::isnormal(rssi)) {
    return result;
  }

  // Get view of the IDFT input and zero it.
  span<cf_t> idft_input = idft.get_input();
  ocuduvec::zero(idft_input);

  for (unsigned i_sequence = 0; i_sequence != nof_sequences; ++i_sequence) {
    // Range of preambles to detect within this sequence.
    interval<unsigned> sequence_preambles(i_sequence * nof_shifts, (i_sequence + 1) * nof_shifts);

    // Skip sequence if it does not overlap with the preambles to detect.
    if (!preamble_indices.overlaps(sequence_preambles)) {
      continue;
    }

    // Prepare root sequence configuration.
    prach_generator::configuration generator_config;
    generator_config.format                = config.format;
    generator_config.root_sequence_index   = config.root_sequence_index;
    generator_config.preamble_index        = i_sequence * nof_shifts;
    generator_config.restricted_set        = config.restricted_set;
    generator_config.zero_correlation_zone = config.zero_correlation_zone;

    // Generate root sequence.
    span<const cf_t> root = generator->generate(generator_config);

    // A carrier frequency offset of one subcarrier cyclically shifts the correlation by the inverse of the root modulo
    // L_ra. The shift follows from the phase increment between consecutive subcarriers of the root sequence, which
    // grows linearly with the subcarrier index.
    float  phase_slope   = std::arg((root[2] * std::conj(root[1])) * std::conj(root[1] * std::conj(root[0])));
    double alias_spacing = static_cast<double>(phase_slope) * static_cast<double>(dft_size) / (2.0 * M_PI);

    // Reserve memory for the LSEs.
    span<float> mod_square_global = span<float>(mod_square_global_storage).first(dft_size);

    // Iterate over all receive ports.
    for (unsigned i_port = 0; i_port != config.nof_rx_ports; ++i_port) {
      // Iterate all PRACH symbols if they are not combined, otherwise process only one PRACH symbol.
      for (unsigned i_symbol = 0, i_symbol_end = (combine_symbols) ? 1 : nof_symbols; i_symbol != i_symbol_end;
           ++i_symbol) {
        // Get a temporary destination for the symbol combination.
        span<cf_t> combined_symbols = span<cf_t>(combined_symbols_storage).first(L_ra);

        // Get view of the preamble.
        span<const cbf16_t> preamble = input.get_symbol(i_port, i_td_occasion, i_fd_occasion, i_symbol);

        // Copy the first PRACH symbol.
        ocuduvec::convert(combined_symbols, preamble);

        // Combine the rest of PRACH symbols.
        if (combine_symbols && (nof_symbols > 1)) {
          for (unsigned i_comb_symbol = 1; i_comb_symbol != nof_symbols; ++i_comb_symbol) {
            ocuduvec::add(combined_symbols,
                          combined_symbols,
                          input.get_symbol(i_port, i_td_occasion, i_fd_occasion, i_comb_symbol));
          }
        }

        // Multiply the preamble by the complex conjugate of the root sequence.
        std::array<cf_t, prach_constants::LONG_SEQUENCE_LENGTH> no_root_temp;
        span<cf_t>                                              no_root = span<cf_t>(no_root_temp).first(L_ra);
        ocuduvec::prod_conj(no_root, combined_symbols, root);

        // Prepare IDFT for correlation.
        ocuduvec::copy(idft_input.first(L_ra / 2 + 1), no_root.last(L_ra / 2 + 1));
        ocuduvec::copy(idft_input.last(L_ra / 2), no_root.first(L_ra / 2));

        // Perform IDFT.
        span<const cf_t> no_root_time_simple = idft.run();

        // Perform the modulus square of the correlation.
        span<float> mod_square = span<float>(mod_square_storage).first(dft_size);
        // The first time, we use the destination storage.
        if ((i_port == 0) && (i_symbol == 0)) {
          mod_square = span<float>(mod_square_global_storage).first(dft_size);
        }
        ocuduvec::modulus_square(mod_square, no_root_time_simple);

        // Normalize the signal: we divide by the DFT size to compensate for the inherent scaling of the DFT, and by
        // L_ra to compensate for the amplitude of the ZC sequence in the frequency domain (provided by
        // by the internal generator in the span "root").
        ocuduvec::sc_prod(mod_square, mod_square, 1.0F / static_cast<float>(dft_size * L_ra));

        // Accumulate the correlation across ports and symbols (we've already selected the right destination if i_port
        // and i_symbol are both zero).
        if ((i_port != 0) || (i_symbol != 0)) {
          ocuduvec::add(mod_square_global, mod_square_global, mod_square);
        }
      }
    }

    // Now, look for a preamble inside each NCS window.
    for (unsigned i_window = 0; i_window != nof_shifts; ++i_window) {
      // Calculate preamble index corresponding to this sequence and shift.
      unsigned preamble_index = i_sequence * nof_shifts + i_window;

      // Skip preamble if it is not contained within the preambles to detect.
      if (!preamble_indices.contains(preamble_index)) {
        continue;
      }

      // window_start is the last correlation sample before the position of a preamble without delay, since the cyclic
      // shift does not fall on an integer sample of the correlation. window_offset is the distance between them.
      unsigned window_start = (dft_size - divide_ceil(N_cs * i_window * dft_size, L_ra)) % dft_size;
      double   window_offset =
          static_cast<double>(divide_ceil(N_cs * i_window * dft_size, L_ra)) -
          static_cast<double>(N_cs * i_window) * static_cast<double>(dft_size) / static_cast<double>(L_ra);
      // The reference noise level is calculated over the window, extended by window_margin samples to the left.
      unsigned window_margin = window_width;
      if (short_window) {
        window_margin = std::min(window_margin_default, window_width);
      }

      // Circular access to the correlation, with indices relative to the window start.
      auto correlation_at = [&mod_square_global, window_start, dft_size](int i_sample) {
        int dft_size_int = static_cast<int>(dft_size);
        return mod_square_global[((static_cast<int>(window_start) + i_sample) % dft_size_int + dft_size_int) %
                                 dft_size_int];
      };

      // Copy the samples of the reference, which also contains the window and one sample after it.
      unsigned reference_width = window_width + window_margin + 1;
      ocudu_assert(reference_width <= reference_storage.size(),
                   "PRACH: reference width {} exceeds the maximum of {}.",
                   reference_width,
                   reference_storage.size());
      span<float> reference_samples = span<float>(reference_storage).first(reference_width);
      // The reference wraps around the correlation, more than once if it is longer than the correlation itself.
      for (unsigned i_copied = 0, i_source = ((window_start + dft_size) - window_margin) % dft_size;
           i_copied != reference_width;
           i_source = 0) {
        unsigned nof_samples = std::min(reference_width - i_copied, dft_size - i_source);
        ocuduvec::copy(reference_samples.subspan(i_copied, nof_samples),
                       mod_square_global.subspan(i_source, nof_samples));
        i_copied += nof_samples;
      }
      span<const float> window_samples = reference_samples.subspan(window_margin - 1, window_width + 2);

      // Find the strongest local maximum of the correlation that belongs to the window. A sample that is not a local
      // maximum belongs to the lobe of a peak. A local maximum belongs to the window only if its interpolated position
      // is between the position of the preamble without delay and the window length after it, both moved back by a
      // tolerance for estimation errors and UEs slightly ahead in time. The search covers one or two samples of the
      // adjacent windows, whose peaks are therefore skipped.
      unsigned delay         = 0;
      float    peak          = 0.0F;
      double   delay_samples = 0.0;
      for (unsigned i_sample = 1; i_sample != window_width + 1; ++i_sample) {
        float value = window_samples[i_sample];
        if ((value <= peak) || (value < window_samples[i_sample - 1]) || (value <= window_samples[i_sample + 1])) {
          continue;
        }

        // Refine the position with a parabolic interpolation of the correlation amplitude around the local maximum.
        float amplitude_prev = std::sqrt(window_samples[i_sample - 1]);
        float amplitude_peak = std::sqrt(value);
        float amplitude_next = std::sqrt(window_samples[i_sample + 1]);
        float curvature      = amplitude_prev - 2.0F * amplitude_peak + amplitude_next;
        float fine_delay     = 0.0F;
        if (curvature < 0.0F) {
          fine_delay = std::clamp(0.5F * (amplitude_prev - amplitude_next) / curvature, -0.5F, 0.5F);
        }
        double candidate_delay = static_cast<double>(i_sample - 1) + fine_delay - window_offset;
        if ((candidate_delay < -window_tolerance) || (candidate_delay >= window_length - window_tolerance)) {
          continue;
        }

        delay         = i_sample - 1;
        peak          = value;
        delay_samples = candidate_delay;
      }
      if (peak == 0.0F) {
        continue;
      }

      // We assume that the energy of the correlation is concentrated in lobe_width samples (the Sinc resulting from
      // taking the iDFT of the samples after matching the root sequence is very "tall", i.e. the main lobe is very
      // short, since L_ra is close to dft_size).
      unsigned lobe_width = 3;
      ocudu_assert(lobe_width < window_margin,
                   "PRACH: window width {} and lobe width {} are incompatible.",
                   window_width,
                   lobe_width);
      unsigned lobe_first  = window_margin + delay - lobe_width / 2;
      float    lobe_energy = ocuduvec::accumulate(reference_samples.subspan(lobe_first, lobe_width));
      auto     is_in_lobe  = [lobe_first, lobe_width](unsigned i_sample) {
        return (i_sample >= lobe_first) && (i_sample < lobe_first + lobe_width);
      };

      // The extension of the reference overlaps the window of the next preamble index, so a preamble detected there
      // would inflate the reference and mask a preamble in this window. Samples well above the median are therefore
      // excluded, together with the lobe of the current peak.
      //
      // A sample exceeds the outlier level only if the median is below the largest sample outside the lobe divided by
      // the outlier factor, that is, if more than half of the samples are below that value. Most windows do not meet
      // that condition, so the median is only calculated when needed.
      float max_outside_lobe = 0.0F;
      for (unsigned i_sample = 0; i_sample != reference_width; ++i_sample) {
        if (!is_in_lobe(i_sample)) {
          max_outside_lobe = std::max(max_outside_lobe, reference_samples[i_sample]);
        }
      }
      unsigned nof_below_bound = 0;
      for (float value : reference_samples) {
        nof_below_bound += (value * reference_outlier_factor < max_outside_lobe) ? 1 : 0;
      }
      float outlier_level = std::numeric_limits<float>::infinity();
      if (nof_below_bound > reference_width / 2) {
        span<float> reference_sorted = span<float>(reference_sorted_storage).first(reference_width);
        ocuduvec::copy(reference_sorted, reference_samples);
        std::nth_element(
            reference_sorted.begin(), reference_sorted.begin() + reference_width / 2, reference_sorted.end());
        outlier_level = reference_outlier_factor * reference_sorted[reference_width / 2];
      }

      float    reference      = 0.0F;
      unsigned nof_ref_sample = 0;
      for (unsigned i_sample = 0; i_sample != reference_width; ++i_sample) {
        float value = reference_samples[i_sample];
        if (is_in_lobe(i_sample) || (value > outlier_level)) {
          continue;
        }
        reference += value;
        ++nof_ref_sample;
      }
      if (nof_ref_sample == 0) {
        continue;
      }

      float metric = (lobe_energy / static_cast<float>(lobe_width)) / (reference / static_cast<float>(nof_ref_sample));

      // Compare with the threshold.
      if (metric > threshold) {
        // A strong preamble in an adjacent window leaks into this one through the sidelobes of its correlation peak.
        // Since the reference excludes the adjacent peak, at high SNR the leakage alone can exceed the threshold.
        // Discard the peak if another sample is stronger than the peak by more than the sidelobe attenuation at that
        // distance. The correlation is a periodic sinc whose sidelobes decay with the square of the distance. Two peaks
        // two samples apart cannot be resolved, so the peak must also be the strongest sample at that distance.
        bool  is_sidelobe     = false;
        float lobe_spacing    = static_cast<float>(L_ra) / static_cast<float>(dft_size);
        int   sidelobe_search = 2 * static_cast<int>(window_width);
        for (int offset = -sidelobe_search; (offset <= sidelobe_search) && !is_sidelobe; ++offset) {
          // Skip the lobe of the peak itself.
          if (std::abs(offset) <= 1) {
            continue;
          }
          int   i_window_sample = static_cast<int>(delay) + offset;
          float sinc_arg        = static_cast<float>(M_PI) * static_cast<float>(std::abs(offset)) * lobe_spacing;
          float sidelobe_level =
              (std::abs(offset) == 2) ? 1.0F : std::min(max_sidelobe_level, sidelobe_margin / (sinc_arg * sinc_arg));
          is_sidelobe = (peak < correlation_at(i_window_sample) * sidelobe_level);
        }
        if (is_sidelobe) {
          continue;
        }

        // A carrier frequency offset leaks the correlation peak of a preamble into aliases at multiples of
        // alias_spacing. For an offset of epsilon subcarriers, the alias of order m carries the power of the main lobe
        // scaled by sinc(m - epsilon)^2 / sinc(epsilon)^2. Discard the peak if its lobe is weaker than that bound,
        // evaluated for the largest supported offset, with respect to a local maximum at one of its alias positions.
        // An alias is a shifted copy of the main lobe, so the interpolated positions must also match.
        bool  is_alias = false;
        float sinc_max_cfo =
            std::sin(static_cast<float>(M_PI) * max_cfo_fraction) / (static_cast<float>(M_PI) * max_cfo_fraction);
        auto lobe_energy_at = [&correlation_at](int i_center) {
          return correlation_at(i_center - 1) + correlation_at(i_center) + correlation_at(i_center + 1);
        };
        double peak_position = delay_samples + window_offset;
        for (unsigned alias_order = 1; (alias_order <= max_alias_order) && !is_alias; ++alias_order) {
          float order_arg   = static_cast<float>(M_PI) * (static_cast<float>(alias_order) - max_cfo_fraction);
          float margin      = (alias_order == 1) ? first_alias_margin : alias_margin;
          float alias_level = std::min(1.0F, margin / (order_arg * order_arg * sinc_max_cfo * sinc_max_cfo));
          for (double sign : {-1.0, 1.0}) {
            double alias_offset =
                std::remainder(sign * static_cast<double>(alias_order) * alias_spacing, static_cast<double>(dft_size));
            // Skip the aliases that fall on the lobe of the peak itself.
            if (std::abs(alias_offset) < 2.0) {
              continue;
            }
            // Find the strongest local maximum around the alias position.
            double alias_position = peak_position + alias_offset;
            int    alias_center   = static_cast<int>(std::lround(alias_position));
            int    alias_sample   = alias_center;
            float  alias_peak     = 0.0F;
            for (int i_sample = alias_center - 1; i_sample != alias_center + 2; ++i_sample) {
              float value = correlation_at(i_sample);
              if ((value > alias_peak) && (value >= correlation_at(i_sample - 1)) &&
                  (value > correlation_at(i_sample + 1))) {
                alias_sample = i_sample;
                alias_peak   = value;
              }
            }
            if (alias_peak == 0.0F) {
              continue;
            }
            float amplitude_prev = std::sqrt(correlation_at(alias_sample - 1));
            float amplitude_peak = std::sqrt(alias_peak);
            float amplitude_next = std::sqrt(correlation_at(alias_sample + 1));
            float curvature      = amplitude_prev - 2.0F * amplitude_peak + amplitude_next;
            float fine_position  = 0.0F;
            if (curvature < 0.0F) {
              fine_position = std::clamp(0.5F * (amplitude_prev - amplitude_next) / curvature, -0.5F, 0.5F);
            }
            double position_tolerance =
                (alias_order == 1) ? alias_position_tolerance : high_order_alias_position_tolerance;
            if (std::abs(static_cast<double>(alias_sample) + fine_position - alias_position) >= position_tolerance) {
              continue;
            }
            if (lobe_energy >= lobe_energy_at(alias_sample) * alias_level) {
              continue;
            }
            // A first-order alias comes with the alias of the opposite order, on the other side of the peak it comes
            // from, which is weaker by a bounded amount. A preamble that only happens to sit at the position of a
            // first-order alias does not have it.
            if (alias_order == 1) {
              int   opposite_center = static_cast<int>(std::lround(alias_position + alias_offset));
              float opposite_energy = std::max({lobe_energy_at(opposite_center - 1),
                                                lobe_energy_at(opposite_center),
                                                lobe_energy_at(opposite_center + 1)});
              if (opposite_energy * max_first_alias_asymmetry < lobe_energy) {
                continue;
              }
            }
            is_alias = true;
            break;
          }
        }
        if (is_alias) {
          continue;
        }

        delay_samples = std::max(0.0, delay_samples);

        prach_detection_result::preamble_indication& info = result.preambles.emplace_back();
        info.preamble_index                               = preamble_index;
        info.time_advance = phy_time_unit::from_seconds(delay_samples / sampling_rate_Hz);
        // Normalize the detection metric with respect to the threshold.
        info.detection_metric = metric / threshold;

        // Compute preamble power.
        unsigned power_normalization = config.nof_rx_ports * L_ra * nof_symbols;
        if (combine_symbols) {
          power_normalization *= nof_symbols;
        }
        float preamble_power   = lobe_energy / static_cast<float>(power_normalization);
        info.preamble_power_dB = convert_power_to_dB(preamble_power);
      }
    }
  }

  return result;
}
