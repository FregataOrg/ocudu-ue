// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "prach_detector_generic_thresholds.h"
#include "ocudu/adt/span.h"
#include "ocudu/adt/to_array.h"
#include "ocudu/ran/prach/prach_format_type.h"
#include "ocudu/ran/prach/prach_subcarrier_spacing.h"
#include <limits>
#include <vector>

using namespace ocudu;
using namespace detail;

/// Overloaded less-than comparison operator.
static bool operator<(const threshold_params& lhs, const threshold_params& rhs)
{
  if (lhs.nof_rx_ports < rhs.nof_rx_ports) {
    return true;
  }
  if (lhs.nof_rx_ports > rhs.nof_rx_ports) {
    return false;
  }

  // If we are here, nof_rx_ports is equal.
  if (lhs.scs < rhs.scs) {
    return true;
  }
  if (lhs.scs > rhs.scs) {
    return false;
  }

  // If we are here, nof_rx_ports and scs are equal.
  if (lhs.format < rhs.format) {
    return true;
  }
  if (lhs.format > rhs.format) {
    return false;
  }

  // If we are here, nof_rx_ports, scs and format are equal.
  if (lhs.zero_correlation_zone < rhs.zero_correlation_zone) {
    return true;
  }
  if (lhs.zero_correlation_zone > rhs.zero_correlation_zone) {
    return false;
  }

  return false;
}

/// Overloaded equal-to comparison operator.
static bool operator==(const threshold_params& lhs, const threshold_params& rhs)
{
  if (lhs.nof_rx_ports != rhs.nof_rx_ports) {
    return false;
  }

  // If we are here, nof_rx_ports is equal.
  if (lhs.scs != rhs.scs) {
    return false;
  }

  // If we are here, nof_rx_ports and scs are equal.
  if (lhs.format != rhs.format) {
    return false;
  }

  // If we are here, nof_rx_ports, scs and format are equal.
  if (lhs.zero_correlation_zone != rhs.zero_correlation_zone) {
    return false;
  }

  return true;
}

namespace {

/// Manages the mapping between PRACH configuration and the (threshold, margin) pairs.
class threshold_and_margin_finder
{
public:
  /// Mapping between PRACH configuration and threshold value.
  struct threshold_entry {
    /// Subset of PRACH configuration parameters affecting the threshold value.
    threshold_params configuration;
    /// Threshold value and search margin.
    threshold_and_margin_type threshold_and_margin;
    /// Threshold quality flag.
    threshold_flag flag;
  };

  /// Constructor: receives the list of pairings and ensures it is sorted.
  explicit threshold_and_margin_finder(span<const threshold_entry> in) :
    sorted_thresholds_and_margins(in.begin(), in.end())
  {
    std::sort(sorted_thresholds_and_margins.begin(),
              sorted_thresholds_and_margins.end(),
              [](const threshold_entry& a, const threshold_entry& b) { return (a.configuration < b.configuration); });
  }

  /// Retrieves the (threshold, margin) pair corresponding to the given configuration.
  threshold_and_margin_type get(const threshold_params& params) const
  {
    auto it =
        std::lower_bound(sorted_thresholds_and_margins.begin(),
                         sorted_thresholds_and_margins.end(),
                         params,
                         [](const threshold_entry& a, const threshold_params& b) { return (a.configuration < b); });

    if (it != sorted_thresholds_and_margins.end()) {
      return it->threshold_and_margin;
    }

    // todo(david): once all cases are covered, replace this by a ocudu_assert.
    if (is_long_preamble(params.format)) {
      return {/* threshold */ 2.0F, /* combine symbols */ false, /* margin */ 5};
    }
    return {/* threshold */ 0.3F, /* combine symbols */ false, /* margin */ 12};
  }

  /// Checks the quality flag of the threshold for the given configurations.
  threshold_flag check_flag(const threshold_params& params) const
  {
    auto it =
        std::lower_bound(sorted_thresholds_and_margins.begin(),
                         sorted_thresholds_and_margins.end(),
                         params,
                         [](const threshold_entry& a, const threshold_params& b) { return (a.configuration < b); });

    if ((it != sorted_thresholds_and_margins.end()) && (it->configuration == params)) {
      return it->flag;
    }
    return threshold_flag::red;
  }

private:
  /// Sorted list of thresholds.
  std::vector<threshold_entry> sorted_thresholds_and_margins;
};

using th_flag = threshold_flag;

} // namespace

/// Unsorted list of thresholds.
static constexpr auto all_threshold_and_margins = to_array<threshold_and_margin_finder::threshold_entry>({
    // clang-format off
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {7.7428F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {9.8100F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {9.1142F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {8.6152F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {8.3195F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {8.2364F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {8.0809F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {7.8912F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {7.7995F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {7.8282F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {7.8267F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {7.9099F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {7.8872F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {7.7630F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {7.8763F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {7.8089F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {4.9161F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {5.2651F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {5.1270F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {5.0069F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {4.9515F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {4.9374F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {4.8462F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {4.8811F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {4.8290F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {4.8584F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {4.8331F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {4.8764F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {4.8953F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {4.8983F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {4.8822F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {4.8822F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {3.3436F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {3.3842F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {3.3505F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {3.3370F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {3.2987F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {3.2829F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {3.2823F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {3.2949F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {3.3164F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {3.3268F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {3.3529F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {3.3656F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {3.3854F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {3.3449F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {3.3504F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {3.3434F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {8.4143F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {9.8181F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {8.8695F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {8.7640F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {8.2642F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {8.0432F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {7.8707F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {7.8003F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {7.7352F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {7.7233F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {7.7390F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {7.8003F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {7.8715F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {7.8715F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {8.1237F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {8.1898F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {5.1778F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {5.2055F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {5.0544F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {5.0274F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {4.9039F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {4.8309F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {4.7939F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {4.8064F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {4.7508F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {4.7869F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {4.7483F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {4.8277F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {4.8281F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {4.8800F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {4.9818F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {5.0899F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {3.5595F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {3.4376F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {3.3850F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {3.3702F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {3.3169F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {3.2735F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {3.2837F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {3.2556F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {3.2889F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {3.3035F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {3.3266F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {3.3339F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {3.3592F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {3.3878F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {3.4466F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {3.5010F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {3.3908F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {3.3844F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {3.3504F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {3.3368F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {3.2986F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {3.2828F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {3.2824F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {3.2950F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {3.3165F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {3.3269F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {3.3527F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {3.3655F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {3.3764F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {3.3676F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.037F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.037F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {2.5011F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {2.4596F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {2.4434F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {2.4212F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {2.3981F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {2.4065F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {2.4110F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {2.4204F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {2.4185F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {2.4390F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {2.4532F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {2.4672F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {2.4839F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {2.4877F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.025F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.025F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {1.9588F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {1.9302F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {1.9142F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {1.9142F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {1.9031F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {1.9102F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {1.9157F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {1.9186F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {1.9251F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {1.9276F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {1.9452F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {1.9445F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {1.9503F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {1.9670F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.018F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.018F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {8.1310F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {1.010F, /* combine symbols */ true, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {8.0854F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {7.9984F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {7.8201F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {7.8035F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {7.7845F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {7.7833F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {7.6627F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {7.6293F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {7.7051F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {7.7341F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {7.7191F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {7.7947F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {7.9304F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {8.0540F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {5.1316F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {5.2399F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {4.7993F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {4.8009F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {4.8014F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {4.8024F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {4.8550F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {4.7857F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {4.8104F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {4.8279F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {4.8834F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {4.8626F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {4.8840F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {4.9526F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {5.0033F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {5.0677F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {3.5539F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {3.4188F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {3.3052F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {3.2996F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {3.2769F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {3.2686F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {3.2797F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {3.3020F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {3.2990F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {3.3105F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {3.3308F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {3.3548F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {3.3840F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {3.4433F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {3.4548F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {3.5001F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {14.8911F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {13.1626F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {12.4858F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {12.0405F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {11.6609F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {11.5881F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {11.0809F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {11.1672F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {10.9938F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {11.3339F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {11.2176F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {6.3256F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {0.692F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {10.1132F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {7.5044F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {7.0248F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {6.8381F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {6.5451F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {6.4784F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {6.3557F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {6.3866F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {6.2748F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {6.2756F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {6.2790F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {6.3585F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {6.3143F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {6.3442F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {4.1097F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {0.406F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {5.2092F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {4.4086F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {4.2607F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {4.1646F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {4.0736F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {4.0794F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {4.0571F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {4.0353F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {3.9837F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {4.0198F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {4.0225F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {4.0423F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {4.0919F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {14.8910F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {13.1627F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {12.4857F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {12.0406F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {11.6609F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {11.5881F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {11.0809F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {11.1672F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {10.9938F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {11.3339F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {11.2176F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {6.3256F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {0.686F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {10.1132F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {7.5044F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {7.0249F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {6.8381F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {6.5451F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {6.4784F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {6.3557F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {6.3866F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {6.2748F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {6.2756F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {6.2790F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {6.3585F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {6.3143F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {6.3442F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {4.1097F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {0.401F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {5.2092F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {4.4086F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {4.2606F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {4.1646F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {4.0736F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {4.0794F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {4.0571F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {4.0353F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {3.9838F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {4.0198F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {4.0225F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {4.0423F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {4.0918F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {14.8910F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {13.1627F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {12.4857F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {12.0406F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {11.6609F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {11.5881F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {11.0809F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {11.1672F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {10.9938F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {11.3339F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {11.2705F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {11.2176F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {6.3256F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {0.686F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {10.1132F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {7.5044F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {7.0249F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {6.8381F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {6.5451F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {6.4784F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {6.3557F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {6.3866F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {6.2748F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {6.2756F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {6.2790F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {6.3585F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {6.3143F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {6.3442F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {4.1097F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {0.401F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {5.2092F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {4.4086F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {4.2606F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {4.1646F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {4.0736F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {4.0794F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {4.0571F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {4.0353F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {3.9838F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {4.0198F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {4.0225F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {4.0423F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {4.0918F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {10.4942F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {15.1478F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {13.1352F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {12.1386F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {12.0394F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {11.8820F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {11.2853F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {11.0825F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {10.8313F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {10.7590F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {10.6253F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {10.5689F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {10.3833F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {6.2438F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {0.688F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {10.1553F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {7.7182F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {7.1070F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {6.7500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {6.5218F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {6.4741F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {6.3267F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {6.3894F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {6.2917F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {6.2585F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {6.2160F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {6.2269F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {6.2595F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {6.2179F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {4.0701F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {0.402F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {5.1358F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {4.4294F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {4.2600F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {4.1142F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {4.0768F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {4.0926F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {4.0153F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {4.0539F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {4.0586F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {4.0281F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {4.0411F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {0.118F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {0.119F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 0}, {0.352F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 4}, {15.1478F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 5}, {0.863F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 6}, {0.786F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 7}, {0.776F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 8}, {0.699F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 9}, {0.633F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 10}, {0.607F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 11}, {0.518F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 12}, {0.464F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 13}, {0.392F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 14}, {0.349F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 15}, {0.353F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 0}, {0.194F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 1}, {0.694F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 2}, {0.611F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 3}, {0.550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 4}, {0.510F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 5}, {0.452F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 6}, {0.411F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 7}, {0.400F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 8}, {0.367F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 9}, {0.340F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 10}, {0.323F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 11}, {0.282F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 12}, {0.256F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 13}, {0.212F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 14}, {0.193F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 15}, {0.193F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 0}, {0.118F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 1}, {0.404F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 2}, {0.362F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 3}, {0.328F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 4}, {0.301F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 5}, {0.272F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 6}, {0.247F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 7}, {0.242F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 8}, {0.222F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 9}, {0.205F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 10}, {0.195F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 11}, {0.170F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 12}, {0.155F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 14}, {0.119F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A2, /* ZCZ */ 15}, {0.119F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 0}, {0.249F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 1}, {1.380F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 2}, {1.238F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 3}, {1.072F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 4}, {0.973F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 5}, {0.870F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 6}, {0.781F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 7}, {0.766F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 8}, {0.696F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 9}, {0.643F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 10}, {0.593F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 11}, {0.522F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 12}, {0.465F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 13}, {0.388F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 14}, {0.304F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 15}, {0.247F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 0}, {0.142F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 1}, {0.676F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 2}, {0.620F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 3}, {0.548F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 4}, {0.507F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 5}, {0.450F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 6}, {0.414F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 7}, {0.409F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 8}, {0.375F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 9}, {0.345F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 10}, {0.326F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 11}, {0.283F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 12}, {0.256F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 13}, {0.216F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 14}, {0.170F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 15}, {0.140F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 0}, {0.086F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 1}, {0.403F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 2}, {0.360F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 3}, {0.322F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 4}, {0.297F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 5}, {0.267F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 6}, {0.244F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 7}, {0.241F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 8}, {0.220F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 9}, {0.205F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 10}, {0.195F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 11}, {0.172F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 12}, {0.154F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 14}, {0.104F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A3, /* ZCZ */ 15}, {0.086F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 0}, {0.251F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 1}, {1.359F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 2}, {1.224F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 3}, {1.069F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 4}, {0.986F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 5}, {0.868F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 6}, {0.783F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 7}, {0.770F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 8}, {0.705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 9}, {0.637F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 10}, {0.611F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 11}, {0.524F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 12}, {0.468F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 13}, {0.391F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 14}, {0.302F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 15}, {0.249F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 0}, {0.143F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 1}, {0.696F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 2}, {0.623F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 3}, {0.549F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 4}, {0.506F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 5}, {0.453F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 6}, {0.414F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 7}, {0.405F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 8}, {0.372F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 9}, {0.342F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 10}, {0.325F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 11}, {0.283F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 12}, {0.253F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 13}, {0.215F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 14}, {0.171F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 15}, {0.142F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 0}, {0.086F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 1}, {0.399F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 2}, {0.360F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 3}, {0.324F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 4}, {0.297F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 5}, {0.273F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 6}, {0.248F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 7}, {0.243F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 8}, {0.224F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 9}, {0.208F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 10}, {0.196F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 11}, {0.172F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 12}, {0.155F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 14}, {0.104F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A3, /* ZCZ */ 15}, {0.087F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  {10.5750F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  {27.9500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  {16.8250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  {14.3750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  {12.9250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  {12.1250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  {12.0250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  {11.5650F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  {11.3550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, {11.2050F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, {10.9050F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, {10.7550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, {10.6650F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, {10.6050F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, {10.5450F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  { 6.3100F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  {10.1850F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  { 7.7550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  { 7.2100F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  { 6.8100F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  { 6.6300F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  { 6.5900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  { 6.4700F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  { 6.4300F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, { 6.4100F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, { 6.3300F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, { 6.3100F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, { 6.2900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, { 6.2900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, { 6.3100F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  { 4.1150F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  { 5.1500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  { 4.4450F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  { 4.2950F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  { 4.1850F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  { 4.1450F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  { 4.1150F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  { 4.0750F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  { 4.0750F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, { 4.0650F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, { 4.0550F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, { 4.0650F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, { 4.0550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, { 4.0850F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, { 4.1250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  {10.5750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  {28.1500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  {16.6750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  {14.4250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  {12.8750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  {12.1250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  {12.0150F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  {11.6550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  {11.3250F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, {11.1750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, {10.9050F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, {10.8150F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, {10.5750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, {10.5450F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, {10.5450F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  { 6.3500F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  {10.1550F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  { 7.6900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  { 7.1500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  { 6.7900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  { 6.6100F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  { 6.5900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  { 6.4900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  { 6.4300F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, { 6.3900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, { 6.3300F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, { 6.2900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, { 6.2900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, { 6.2900F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, { 6.3100F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  { 4.1250F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  { 5.1500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  { 4.4750F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  { 4.3050F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  { 4.1850F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  { 4.1350F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  { 4.1150F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  { 4.0850F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  { 4.0650F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, { 4.0650F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, { 4.0550F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, { 4.0650F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, { 4.0550F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, { 4.0750F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, { 4.1050F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {0.044F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {0.217F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {0.193F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {0.172F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {0.159F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {0.145F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {0.131F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {0.129F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {0.119F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {0.110F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {0.104F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {0.092F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {0.083F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {0.071F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {0.056F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {0.044F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {0.033F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {0.162F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {0.145F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {0.129F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {0.119F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {0.108F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {0.098F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {0.096F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {0.088F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {0.082F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {0.078F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {0.068F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {0.062F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {0.053F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {0.042F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {0.033F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {0.081F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {0.404F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {0.363F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {0.322F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {0.298F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {0.268F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {0.246F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {0.241F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {0.219F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {0.205F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {0.197F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {0.171F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {0.155F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {0.105F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {0.081F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 0}, {0.181F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 1}, {1.379F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 2}, {1.232F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 3}, {1.082F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 4}, {0.986F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 5}, {0.890F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 6}, {0.792F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 7}, {0.769F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 8}, {0.706F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 9}, {0.643F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 10}, {0.607F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 11}, {0.524F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 12}, {0.479F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 13}, {0.390F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 14}, {0.305F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 15}, {0.211F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 0}, {0.103F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 1}, {0.693F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 2}, {0.630F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 3}, {0.556F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 4}, {0.516F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 5}, {0.455F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 6}, {0.416F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 7}, {0.400F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 8}, {0.369F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 9}, {0.344F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 10}, {0.323F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 11}, {0.280F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 12}, {0.254F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 13}, {0.217F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 14}, {0.170F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 15}, {0.121F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 0}, {0.064F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 1}, {0.404F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 2}, {0.368F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 3}, {0.326F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 4}, {0.301F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 5}, {0.271F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 6}, {0.248F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 7}, {0.241F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 8}, {0.223F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 9}, {0.208F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 10}, {0.195F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 11}, {0.172F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 12}, {0.156F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 13}, {0.132F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 14}, {0.105F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C0, /* ZCZ */ 15}, {0.075F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 0}, {0.180F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 1}, {1.363F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 2}, {1.231F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 3}, {1.081F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 4}, {0.980F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 5}, {0.865F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 6}, {0.784F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 7}, {0.768F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 8}, {0.696F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 9}, {0.643F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 10}, {0.600F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 11}, {0.521F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 12}, {0.465F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 13}, {0.385F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 14}, {0.304F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 15}, {0.213F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 0}, {0.104F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 1}, {0.686F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 2}, {0.620F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 3}, {0.555F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 4}, {0.510F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 5}, {0.460F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 6}, {0.420F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 7}, {0.406F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 8}, {0.370F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 9}, {0.344F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 10}, {0.326F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 11}, {0.283F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 12}, {0.258F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 13}, {0.215F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 14}, {0.171F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 15}, {0.122F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 0}, {0.064F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 1}, {0.403F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 2}, {0.361F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 3}, {0.321F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 4}, {0.300F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 5}, {0.271F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 6}, {0.248F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 7}, {0.242F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 8}, {0.223F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 9}, {0.205F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 10}, {0.195F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 11}, {0.171F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 12}, {0.155F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 13}, {0.130F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 14}, {0.105F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C0, /* ZCZ */ 15}, {0.075F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 0}, {0.183F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 1}, {1.438F, /* combine symbols */ false, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 2}, {1.268F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 3}, {1.111F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 4}, {1.010F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 5}, {0.895F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 6}, {0.808F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 7}, {0.787F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 8}, {0.711F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 9}, {0.651F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 10}, {0.613F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 11}, {0.531F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 12}, {0.472F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 13}, {0.395F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 14}, {0.308F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 15}, {0.217F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 0}, {0.105F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 1}, {0.713F, /* combine symbols */ false, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 2}, {0.633F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 3}, {0.565F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 4}, {0.517F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 5}, {0.463F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 6}, {0.422F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 7}, {0.413F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 8}, {0.378F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 9}, {0.347F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 10}, {0.329F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 11}, {0.288F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 12}, {0.258F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 13}, {0.218F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 14}, {0.172F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::C0, /* ZCZ */ 15}, {0.123F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 0}, {0.115F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 1}, {1.358F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 2}, {1.236F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 3}, {1.074F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 4}, {0.972F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 5}, {0.874F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 6}, {0.778F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 7}, {0.768F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 8}, {0.694F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 9}, {0.641F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 10}, {0.612F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 11}, {0.521F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 12}, {0.467F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 13}, {0.388F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 14}, {0.306F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 15}, {0.216F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 0}, {0.067F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 1}, {0.695F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 2}, {0.616F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 3}, {0.558F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 4}, {0.511F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 5}, {0.455F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 6}, {0.419F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 7}, {0.408F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 8}, {0.372F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 9}, {0.337F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 10}, {0.322F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 11}, {0.283F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 12}, {0.258F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 13}, {0.215F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 14}, {0.171F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 15}, {0.121F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 0}, {0.041F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 1}, {0.402F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 2}, {0.365F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 3}, {0.326F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 4}, {0.302F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 5}, {0.274F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 6}, {0.248F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 7}, {0.243F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 8}, {0.223F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 9}, {0.206F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 10}, {0.197F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 11}, {0.173F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 12}, {0.156F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 13}, {0.132F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 14}, {0.104F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::C2, /* ZCZ */ 15}, {0.075F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 0}, {0.115F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 1}, {1.351F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 2}, {1.234F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 3}, {1.092F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 4}, {0.993F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 5}, {0.869F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 6}, {0.778F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 7}, {0.764F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 8}, {0.691F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 9}, {0.639F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 10}, {0.606F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 11}, {0.522F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 12}, {0.468F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 13}, {0.392F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 14}, {0.304F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 15}, {0.214F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 0}, {0.065F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 1}, {0.689F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 2}, {0.612F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 3}, {0.548F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 4}, {0.507F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 5}, {0.457F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 6}, {0.414F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 7}, {0.402F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 8}, {0.371F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 9}, {0.343F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 10}, {0.324F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 11}, {0.283F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 12}, {0.255F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 13}, {0.216F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 14}, {0.169F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 15}, {0.121F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 0}, {0.041F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 1}, {0.402F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 2}, {0.364F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 3}, {0.320F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 4}, {0.298F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 5}, {0.272F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 6}, {0.247F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 7}, {0.240F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 8}, {0.221F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 9}, {0.205F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 10}, {0.195F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 11}, {0.171F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 12}, {0.154F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 13}, {0.131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 14}, {0.105F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::C2, /* ZCZ */ 15}, {0.075F, /* combine symbols */ true, 12}, th_flag::green},
    // clang-format on
});

static const threshold_and_margin_finder threshold_and_margin_table(all_threshold_and_margins);

threshold_and_margin_type ocudu::detail::get_threshold_and_margin(const threshold_params& params)
{
  return threshold_and_margin_table.get(params);
}

threshold_flag ocudu::detail::get_threshold_flag(const threshold_params& params)
{
  return threshold_and_margin_table.check_flag(params);
}
