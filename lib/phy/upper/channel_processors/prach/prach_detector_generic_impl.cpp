// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "prach_detector_generic_impl.h"
#include "prach_detector_generic_thresholds.h"
#include "prach_sequence_number.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/interval.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ocuduvec/accumulate.h"
#include "ocudu/ocuduvec/add.h"
#include "ocudu/ocuduvec/compare.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/dot_prod.h"
#include "ocudu/ocuduvec/modulus_square.h"
#include "ocudu/ocuduvec/prod.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_detector_phy_validator.h"
#include "ocudu/ran/prach/prach_cyclic_shifts.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/math/math_utils.h"
#include "ocudu/support/math/mod_math_utils.h"
#include <algorithm>
#include <cstdlib>

using namespace ocudu;

namespace {

/// Correlation peak found in a detection window.
struct window_peak {
  /// Delay of the peak with respect to the window start, in iDFT samples.
  unsigned delay;
  /// Absolute position of the peak in the correlation, in iDFT samples.
  unsigned position;
  /// Correlation energy in the main lobe around the peak.
  float lobe_energy;
  /// True if the peak lies on the slope of a higher peak outside the window.
  bool on_slope;
};

/// Correlation energy and number of samples of a reference window that are covered by main lobes.
struct lobe_exclusion {
  /// Total correlation energy of the excluded samples.
  float energy;
  /// Number of excluded samples.
  unsigned nof_samples;
};

} // namespace

/// Accumulates \c length consecutive elements of \c x starting at \c start, wrapping around the end of \c x.
static float accumulate_circular(span<const float> x, unsigned start, unsigned length)
{
  unsigned end    = start + length;
  float    result = ocuduvec::accumulate(x.subspan(start, std::min<unsigned>(end, x.size()) - start));
  if (end > x.size()) {
    result += ocuduvec::accumulate(x.first(end - x.size()));
  }
  return result;
}

/// \brief Computes the part of a reference window covered by the main lobes of the given peaks.
///
/// Overlapping lobes are merged, so that no sample is excluded twice. The reference window may be longer than the
/// correlation, in which case a lobe may overlap it more than once.
///
/// \param[in] mod_square      Modulus square of the correlation.
/// \param[in] reference_start Start of the reference window.
/// \param[in] reference_width Number of samples of the reference window.
/// \param[in] peaks           Peaks whose main lobes are excluded.
/// \param[in] lobe_width      Number of samples of a main lobe, centered around its peak.
static lobe_exclusion exclude_lobes(span<const float>       mod_square,
                                    unsigned                reference_start,
                                    unsigned                reference_width,
                                    span<const window_peak> peaks,
                                    unsigned                lobe_width)
{
  auto dft_size = static_cast<int>(mod_square.size());
  auto ref_stop = static_cast<int>(reference_width);

  // Main lobes clipped to the reference window, relative to its start.
  static_vector<interval<int>, 3 * prach_constants::MAX_NUM_PREAMBLES> lobes;
  for (const window_peak& peak : peaks) {
    int offset = static_cast<int>((peak.position + 2 * mod_square.size() - lobe_width / 2 - reference_start) %
                                  mod_square.size());
    for (int lobe_start : {offset - dft_size, offset, offset + dft_size}) {
      int start = std::max(lobe_start, 0);
      int stop  = std::min(lobe_start + static_cast<int>(lobe_width), ref_stop);
      if (start < stop) {
        lobes.emplace_back(start, stop);
      }
    }
  }
  std::sort(lobes.begin(), lobes.end());

  // Accumulate the energy of the merged lobes.
  lobe_exclusion result = {0.0F, 0};
  for (unsigned i_lobe = 0, i_lobe_end = lobes.size(); i_lobe != i_lobe_end;) {
    interval<int> merged = lobes[i_lobe++];
    while ((i_lobe != i_lobe_end) && (lobes[i_lobe].start() <= merged.stop())) {
      merged = {merged.start(), std::max(merged.stop(), lobes[i_lobe++].stop())};
    }
    result.energy += accumulate_circular(
        mod_square, (reference_start + static_cast<unsigned>(merged.start())) % mod_square.size(), merged.length());
    result.nof_samples += merged.length();
  }
  return result;
}

/// Largest ratio between the lobe energy of a spurious peak and the lobe energy of the peak that causes it.
static constexpr float mask_peak = 0.5F;

/// \brief Sidelobe mask of the PRACH correlation.
///
/// Returns the largest ratio between the lobe energy of a spurious peak and the lobe energy of the peak that causes it,
/// as a function of the circular distance between the two peaks in ZC sequence samples. The mask is flat
/// within \c mask_width samples, where the main lobe, the first sidelobes and the channel delay spread concentrate the
/// leakage, and it decays as the sidelobe envelope beyond.
static float sidelobe_mask(float distance)
{
  static constexpr float mask_width = 7.0F;

  float ratio = mask_width / distance;
  return mask_peak * std::min(1.0F, ratio * ratio);
}

error_type<std::string> prach_detector_validator_impl::is_valid(const prach_detector::configuration& config) const
{
  if (config.restricted_set != restricted_set_config::UNRESTRICTED) {
    return make_unexpected(fmt::format("Restricted set (i.e., {}) is not supported by the PRACH detector.",
                                       to_string(config.restricted_set)));
  }

  return validate_prach_detector_phy(config.format, config.ra_scs, config.zero_correlation_zone, config.nof_rx_ports);
}

prach_detector_generic_impl::prach_detector_generic_impl(std::unique_ptr<dft_processor>   idft_long_,
                                                         std::unique_ptr<dft_processor>   idft_short_,
                                                         std::unique_ptr<prach_generator> generator_,
                                                         float                            th_scaling) :
  threshold_scaling(th_scaling),
  idft_long(std::move(idft_long_)),
  idft_short(std::move(idft_short_)),
  generator(std::move(generator_))
{
  // Verify IDFT for long preambles.
  ocudu_assert(idft_long, "Invalid IDFT processor.");
  ocudu_assert(idft_long->get_direction() == dft_processor::direction::INVERSE, "Expected IDFT.");
  ocudu_assert(idft_long->get_size() == IDFT_LONG_SIZE,
               "IDFT size for long preambles (i.e., {}) must be {}.",
               idft_long->get_size(),
               IDFT_LONG_SIZE);

  // Verify IDFT for short preambles.
  ocudu_assert(idft_short, "Invalid IDFT processor.");
  ocudu_assert(idft_short->get_direction() == dft_processor::direction::INVERSE, "Expected IDFT.");
  ocudu_assert(idft_short->get_size() == IDFT_SHORT_SIZE,
               "IDFT size for short preambles (i.e., {}) must be {}.",
               idft_short->get_size(),
               IDFT_SHORT_SIZE);

  ocudu_assert(threshold_scaling > 0,
               "The PRACH threshold scaling factor should be a positive number, given {}.",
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
  unsigned L_ra =
      is_short_preamble(config.format) ? prach_constants::SHORT_SEQUENCE_LENGTH : prach_constants::LONG_SEQUENCE_LENGTH;

  // Gets the number of preambles using the same root sequence (i.e., the number of cyclic shifts) and the total
  // number of root sequences needed.
  unsigned nof_shifts    = 1;
  unsigned nof_sequences = prach_constants::MAX_NUM_PREAMBLES;
  if (N_cs != 0) {
    nof_shifts    = std::min(prach_constants::MAX_NUM_PREAMBLES, L_ra / N_cs);
    nof_sequences = divide_ceil(prach_constants::MAX_NUM_PREAMBLES, nof_shifts);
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
  unsigned window_width = (N_cs == 0) ? cp_prach : std::min(N_cs, cp_prach);

  // We assume that the energy of the correlation is concentrated in lobe_width samples (the Sinc resulting from taking
  // the iDFT of the samples after matching the root sequence is very "tall", i.e. the main lobe is very short, since
  // L_ra is close to dft_size).
  static constexpr unsigned lobe_width = 3;
  // The noise estimate is floored to this fraction of the reference energy, which avoids infinite or negative metrics
  // when rounding cancels the noise (e.g., noise-free inputs).
  static constexpr float min_noise_fraction = 1e-6F;
  window_width                              = (window_width * dft_size) / L_ra;

  // When the windows are as long as the cyclic shift, they tile the correlation: each window extends up to the start of
  // the next one, so that no sample between two windows is left out. Since the window starts are rounded, the width
  // of the windows differs by up to one sample.
  bool     tile_windows     = (N_cs != 0) && (N_cs <= cp_prach);
  unsigned max_window_width = tile_windows ? divide_ceil(N_cs * dft_size, L_ra) : window_width;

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

  // The detection window is extended by window_margin units to the left (before the start) when computing the
  // reference noise level. By default, the margin is as wide as the window itself, but not shorter than one eighth of
  // the correlation, so that short windows still have enough noise samples. Since the main lobes of all the peaks are
  // excluded from the reference, a longer margin does not let the adjacent preambles mask the current one.
  unsigned window_margin = std::max(window_width, dft_size / 8);
  // The reference covers the margin, the widest window and one more sample, so that it contains the whole main lobe of
  // a peak at the end of the window. It never exceeds the correlation, so that no sample is counted twice: with long
  // windows (N_cs == 0 or larger than the cyclic prefix), the margin shrinks to the samples outside the window.
  unsigned reference_width = std::min(window_margin + max_window_width + 1, dft_size);

  ocudu_assert((reference_width == dft_size) || (reference_width > max_window_width + 1 + lobe_width),
               "PRACH: window margin {} and lobe width {} are incompatible.",
               window_margin,
               lobe_width);

  // Get number of symbols.
  unsigned nof_symbols = preamble_info.nof_symbols;

  // Preamble power normalization: the DFT size compensates for the inherent scaling of the DFT, L_ra compensates for
  // the amplitude of the ZC sequence in the frequency domain (provided by the internal generator in the span "root"),
  // and the remaining factors compensate for the accumulation across ports and symbols.
  float power_normalization = static_cast<float>(dft_size) * L_ra * L_ra * config.nof_rx_ports * nof_symbols;
  if (combine_symbols) {
    power_normalization *= nof_symbols;
  }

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
  result.rssi_dB          = convert_power_to_dB(rssi);
  result.time_resolution  = phy_time_unit::from_seconds(1.0 / sampling_rate_Hz);
  result.time_advance_max = phy_time_unit::from_seconds(static_cast<double>(max_window_width - 1) / sampling_rate_Hz);

  // Early stop if the RSSI is zero.
  if (!std::isnormal(rssi)) {
    return result;
  }

  // Peaks of the detection windows of the current sequence.
  std::array<window_peak, prach_constants::MAX_NUM_PREAMBLES> windows;

  // Get view of the IDFT input and zero it.
  span<cf_t> idft_input = idft.get_input();
  ocuduvec::zero(idft_input);

  // Modulus square of the correlation, accumulated across ports and symbols.
  span<float> mod_square_global = span<float>(mod_square_global_storage).first(dft_size);

  // Preamble symbols, combined if required.
  span<cf_t> combined_symbols = span<cf_t>(combined_symbols_storage).first(L_ra);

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

    // Iterate over all receive ports.
    for (unsigned i_port = 0; i_port != config.nof_rx_ports; ++i_port) {
      // Iterate all PRACH symbols if they are not combined, otherwise process only one PRACH symbol.
      for (unsigned i_symbol = 0, i_symbol_end = combine_symbols ? 1 : nof_symbols; i_symbol != i_symbol_end;
           ++i_symbol) {
        // Get view of the preamble.
        span<const cbf16_t> preamble = input.get_symbol(i_port, i_td_occasion, i_fd_occasion, i_symbol);

        // Copy the first PRACH symbol.
        ocuduvec::convert(combined_symbols, preamble);

        // Combine the rest of PRACH symbols.
        if (combine_symbols) {
          for (unsigned i_comb_symbol = 1; i_comb_symbol != nof_symbols; ++i_comb_symbol) {
            ocuduvec::add(combined_symbols,
                          combined_symbols,
                          input.get_symbol(i_port, i_td_occasion, i_fd_occasion, i_comb_symbol));
          }
        }

        // Multiply the preamble by the complex conjugate of the root sequence, writing the result directly into the
        // IDFT input so that the correlation is centered around DC.
        ocuduvec::prod_conj(
            idft_input.first(L_ra / 2 + 1), combined_symbols.last(L_ra / 2 + 1), root.last(L_ra / 2 + 1));
        ocuduvec::prod_conj(idft_input.last(L_ra / 2), combined_symbols.first(L_ra / 2), root.first(L_ra / 2));

        // Perform IDFT.
        span<const cf_t> no_root_time_simple = idft.run();

        // Accumulate the modulus square of the correlation across ports and symbols.
        if ((i_port == 0) && (i_symbol == 0)) {
          ocuduvec::modulus_square(mod_square_global, no_root_time_simple);
        } else {
          ocuduvec::modulus_square_and_add(mod_square_global, no_root_time_simple, mod_square_global);
        }
      }
    }

    // Number of windows of this sequence that correspond to valid preamble indices.
    unsigned nof_windows = std::min(nof_shifts, prach_constants::MAX_NUM_PREAMBLES - i_sequence * nof_shifts);

    // Now, look for a preamble inside each NCS window. All the windows of the sequence are evaluated, including those
    // outside the preambles to detect, since their peaks are needed to reject sidelobes.
    for (unsigned i_window = 0; i_window != nof_windows; ++i_window) {
      // window_start corresponds to the ideal position of the current preamble, however, because of channel and delay,
      // we look for it in a window that spans the whole cyclic shift. Peaks caused by preambles in the adjacent windows
      // are rejected afterwards by the sidelobe mask.
      unsigned window_offset = divide_ceil(N_cs * i_window * dft_size, L_ra);
      unsigned window_start  = (dft_size - window_offset) % dft_size;
      unsigned width         = window_width;
      if (tile_windows && (i_window != 0)) {
        width = window_offset - divide_ceil(N_cs * (i_window - 1) * dft_size, L_ra);
      }
      ocudu_assert(window_start + width <= dft_size,
                   "PRACH: detection window [{}, {}) exceeds the iDFT size {}.",
                   window_start,
                   window_start + width,
                   dft_size);

      // Select modulus square view for the window.
      span<float> window_mod_square = mod_square_global.subspan(window_start, width);

      // Find the delay of the peak within the window.
      unsigned delay = ocuduvec::max_element(window_mod_square).first;

      // Accumulate the correlation energy in the main lobe around the peak.
      unsigned lobe_start  = ((window_start + delay + dft_size) - lobe_width / 2) % dft_size;
      float    lobe_energy = accumulate_circular(mod_square_global, lobe_start, lobe_width);

      // With tiled windows, a maximum on the first sample of the window that is lower than the sample before it lies on
      // the slope of a late preamble of another window, since the window starts no later than the zero-delay position
      // of its own preamble. The same holds for a maximum on the last sample, lower than the sample after it, since
      // window i_window ends where window i_window - 1 starts. The first window is followed by the samples left over by
      // the last cyclic shift, where a peak is a late preamble of the first window itself, so its end is not checked.
      bool on_slope = false;
      if (tile_windows) {
        float sample_before = mod_square_global[(window_start + dft_size - 1) % dft_size];
        float sample_after  = mod_square_global[(window_start + width) % dft_size];
        on_slope = ((delay == 0) && (sample_before > window_mod_square[0])) ||
                   ((i_window != 0) && (delay == width - 1) && (sample_after > window_mod_square[width - 1]));
      }

      windows[i_window] = {delay, window_start + delay, lobe_energy, on_slope};
    }

    span<const window_peak> sequence_windows = span<const window_peak>(windows).first(nof_windows);

    // A carrier frequency offset of a fraction of subcarrier leaks each correlation peak into aliases at multiples of
    // d_u ZC samples, where d_u is the inverse of the sequence number u modulo L_ra. The alias of order k carries at
    // most mask_peak / k^2 of the peak energy for offsets up to about 0.4 subcarriers. Since d_u is invertible, any
    // distance of D ZC samples is the alias distance of order k = D * u mod L_ra (or L_ra minus it).
    unsigned logical_root    = config.root_sequence_index + i_sequence;
    unsigned sequence_number = (L_ra == prach_constants::LONG_SEQUENCE_LENGTH)
                                   ? prach_get_sequence_number_long(logical_root)
                                   : prach_get_sequence_number_short(logical_root);

    for (unsigned i_window = 0; i_window != nof_windows; ++i_window) {
      // Calculate preamble index corresponding to this sequence and shift.
      unsigned preamble_index = i_sequence * nof_shifts + i_window;

      // Skip preamble if it is not contained within the preambles to detect.
      if (!preamble_indices.contains(preamble_index)) {
        continue;
      }
      const window_peak& candidate = sequence_windows[i_window];

      // Estimate the noise from the reference window, which ends one sample after the widest window and extends to the
      // left over the margin. The main lobes of all the peaks of the sequence are excluded, so that the preambles in
      // the adjacent windows do not count as noise. A zero reference energy means there is nothing to detect.
      unsigned window_start    = candidate.position - candidate.delay;
      unsigned reference_start = (window_start + 2 * dft_size + max_window_width + 1 - reference_width) % dft_size;
      float    reference       = accumulate_circular(mod_square_global, reference_start, reference_width);
      lobe_exclusion excluded =
          exclude_lobes(mod_square_global, reference_start, reference_width, sequence_windows, lobe_width);
      float    noise             = std::max(reference - excluded.energy, reference * min_noise_fraction);
      unsigned nof_noise_samples = reference_width - excluded.nof_samples;

      // The detection metric is the ratio between the average energy per sample in the main lobe and in the noise.
      float metric = ((noise > 0) && (nof_noise_samples > 0))
                         ? (candidate.lobe_energy * nof_noise_samples) / (noise * lobe_width)
                         : 0.0F;
      // A peak on the slope of a peak outside the window is not detected, but it still masks the other windows and its
      // lobe is still excluded from the noise reference.
      if (!(metric > threshold) || candidate.on_slope) {
        continue;
      }

      // Skip the peak if it is a sidelobe or an alias of the peak in another window of the same sequence, that is, if
      // its lobe energy falls under the mask of the other peak. The other peak does not need to be detected, since a
      // missed preamble leaks into the other windows as well.
      bool is_sidelobe = std::any_of(sequence_windows.begin(), sequence_windows.end(), [&](const window_peak& other) {
        if (&other == &candidate) {
          return false;
        }
        unsigned distance = std::abs(signed_modular_difference(candidate.position, other.position, dft_size));
        // Peaks whose main lobes overlap belong to the same correlation peak, split by a window boundary: only the one
        // with the strongest peak sample is kept, since it is the closest to the actual peak, and exact ties go to the
        // lowest window index. Lobe energies are not compared, since overlapping lobes share most of their samples.
        if (distance < lobe_width) {
          float candidate_peak = mod_square_global[candidate.position];
          float other_peak     = mod_square_global[other.position];
          return (candidate_peak < other_peak) || ((candidate_peak == other_peak) && (&other < &candidate));
        }
        // No mask exceeds the mask peak.
        if (candidate.lobe_energy >= mask_peak * other.lobe_energy) {
          return false;
        }
        // The alias mask applies to the orders of the ZC distances within one iDFT sample of the measured distance,
        // which absorbs the rounding of the peak positions.
        float    mask   = sidelobe_mask(static_cast<float>(distance * L_ra) / static_cast<float>(dft_size));
        unsigned zc_min = divide_ceil((distance - 1) * L_ra, dft_size);
        unsigned zc_max = ((distance + 1) * L_ra) / dft_size;
        for (unsigned zc = zc_min; zc <= zc_max; ++zc) {
          unsigned order = (zc * sequence_number) % L_ra;
          order          = std::min(order, L_ra - order);
          if (order != 0) {
            mask = std::max(mask, mask_peak / static_cast<float>(order * order));
          }
        }
        return candidate.lobe_energy < mask * other.lobe_energy;
      });
      if (is_sidelobe) {
        continue;
      }

      // The window start is rounded down from the ideal zero-delay position of the preamble, N_cs * i_window * dft_size
      // / L_ra samples before the end of the correlation. Correct the delay by the fractional part of that position,
      // without making the time advance negative.
      unsigned ideal_offset     = N_cs * i_window * dft_size;
      double   start_correction = static_cast<double>((L_ra - ideal_offset % L_ra) % L_ra) / L_ra;
      double   delay            = std::max(0.0, static_cast<double>(candidate.delay) - start_correction);

      prach_detection_result::preamble_indication& info = result.preambles.emplace_back();
      info.preamble_index                               = preamble_index;
      info.time_advance                                 = phy_time_unit::from_seconds(delay / sampling_rate_Hz);
      // Normalize the detection metric with respect to the threshold.
      info.detection_metric = metric / threshold;

      // Compute preamble power.
      info.preamble_power_dB = convert_power_to_dB(candidate.lobe_energy / power_normalization);
    }
  }

  return result;
}
