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
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {7.7513F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {8.9222F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {8.5054F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {8.2542F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {8.0541F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {8.1376F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {7.9678F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {7.7468F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {7.7636F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {7.8196F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {7.8345F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {7.8743F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {7.8809F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {7.8057F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {7.8960F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {7.7925F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {4.9181F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {5.0392F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {4.9681F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {4.9388F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {4.8891F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {4.8939F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {4.8564F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {4.8333F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {4.8609F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {4.8429F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {4.8505F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {4.8769F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {4.8880F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {4.9096F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {4.8876F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {4.8724F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 0},  {3.3550F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 1},  {3.3412F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 2},  {3.2996F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 3},  {3.2729F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 4},  {3.2677F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 5},  {3.2849F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 6},  {3.2846F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 7},  {3.3206F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 8},  {3.3038F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 9},  {3.3404F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 10}, {3.3485F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 11}, {3.3770F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 12}, {3.3844F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 13}, {3.3432F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 14}, {3.3651F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::zero, /* ZCZ */ 15}, {3.3511F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {8.4219F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {8.7784F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {8.4136F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {8.2311F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {8.1452F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {7.8904F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {7.7219F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {7.7652F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {7.7035F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {7.7202F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {7.7382F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {7.7972F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {7.9203F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {7.8888F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {8.1180F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {8.2070F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {5.1804F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {4.9916F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {4.8815F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {4.9389F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {4.8313F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {4.7932F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {4.8102F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {4.7896F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {4.7779F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {4.7730F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {4.7573F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {4.8209F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {4.8358F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {4.8800F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {4.9758F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {5.0797F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 0}, {3.5606F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 1}, {3.3447F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 2}, {3.3051F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 3}, {3.3166F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 4}, {3.2910F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 5}, {3.2552F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 6}, {3.2755F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 7}, {3.2673F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 8}, {3.2823F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 9}, {3.3161F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 10}, {3.3189F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 11}, {3.3352F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 12}, {3.3515F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 13}, {3.3983F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 14}, {3.4428F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::one, /* ZCZ */ 15}, {3.5042F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {3.3942F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {3.3414F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {3.2998F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {3.2728F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {3.2676F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {3.2848F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {3.2847F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {3.3207F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {3.3039F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {3.3405F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {3.3484F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {3.3769F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {3.3764F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {3.3639F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.037F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.037F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {2.4971F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {2.4072F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {2.3958F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {2.3989F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {2.3909F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {2.3998F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {2.4161F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {2.4151F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {2.4163F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {2.4461F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {2.4569F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {2.4670F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {2.4814F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {2.4865F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.025F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.025F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 0}, {1.9594F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 1}, {1.9020F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 2}, {1.8908F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 3}, {1.9056F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 4}, {1.9002F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 5}, {1.9064F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 6}, {1.9132F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 7}, {1.9211F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 8}, {1.9280F, /* combine symbols */ false, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 9}, {1.9255F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 10}, {1.9399F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 11}, {1.9445F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 12}, {1.9515F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 13}, {1.9648F, /* combine symbols */ false, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 14}, {0.018F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz1_25, prach_format_type::two, /* ZCZ */ 15}, {0.018F, /* combine symbols */ false, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {8.1351F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {1.010F, /* combine symbols */ true, 5}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {7.9285F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {7.9336F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {7.7521F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {7.7231F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {7.7043F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {7.6876F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {7.6880F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {7.6247F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {7.7136F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {7.7163F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {7.7253F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {7.8056F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {7.9304F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {8.0427F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {5.1414F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {5.0125F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {4.7777F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {4.7687F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {4.7692F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {4.7966F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {4.8210F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {4.7900F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {4.8147F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {4.8289F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {4.8673F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {4.8573F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {4.8791F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {4.9476F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {5.0128F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {5.0976F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 0}, {3.5592F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 1}, {3.2950F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 2}, {3.2804F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 3}, {3.2785F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 4}, {3.2687F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 5}, {3.2840F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 6}, {3.2971F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 7}, {3.2924F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 8}, {3.2947F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 9}, {3.2930F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 10}, {3.3248F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 11}, {3.3592F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 12}, {3.3749F, /* combine symbols */ true, 5}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 13}, {3.4350F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 14}, {3.4583F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz5, prach_format_type::three, /* ZCZ */ 15}, {3.5012F, /* combine symbols */ true, 5}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {11.0327F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {13.1682F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {12.0741F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {11.5319F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {11.4601F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {11.1828F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {11.0516F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {11.0510F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {10.9829F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {10.9949F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {11.0188F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {11.0383F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {10.9641F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {6.2756F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {0.692F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {7.4888F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {6.7959F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {6.6518F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {6.5140F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {6.3828F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {6.2996F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {6.2267F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {6.2289F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {6.2346F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {6.2662F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {6.2376F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {6.3121F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {6.3111F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {6.2966F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 0}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 1}, {0.406F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 2}, {4.3330F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 3}, {4.1692F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 4}, {4.1069F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 5}, {4.0759F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 6}, {4.0300F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 7}, {4.0672F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 8}, {4.0210F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 9}, {4.0127F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 10}, {4.0052F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 11}, {4.0246F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 12}, {4.0048F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 13}, {4.0515F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 14}, {4.0403F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A1, /* ZCZ */ 15}, {4.0702F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {11.0327F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {13.1681F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {12.0741F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {11.5318F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {11.4602F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {11.1828F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {11.0516F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {11.0510F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {10.9829F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {10.9949F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {11.0188F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {11.0383F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {10.9641F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {6.2756F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {0.686F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {7.4888F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {6.7959F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {6.6519F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {6.5140F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {6.3828F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {6.2996F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {6.2267F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {6.2289F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {6.2346F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {6.2662F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {6.2376F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {6.3121F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {6.3111F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {6.2966F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 0}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 1}, {0.401F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 2}, {4.3330F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 3}, {4.1692F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 4}, {4.1068F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 5}, {4.0759F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 6}, {4.0300F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 7}, {4.0672F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 8}, {4.0210F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 9}, {4.0127F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 10}, {4.0053F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 11}, {4.0246F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 12}, {4.0048F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 13}, {4.0515F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 14}, {4.0403F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::A1, /* ZCZ */ 15}, {4.0705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {11.0327F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {13.1681F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {12.0741F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {11.5318F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {11.4602F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {11.1828F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {11.0516F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {11.0510F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {10.9829F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {10.9949F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {11.0188F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {11.0383F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {10.9641F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {6.2756F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {0.686F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {7.4888F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {6.7959F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {6.6519F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {6.5140F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {6.3828F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {6.2996F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {6.2267F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {6.2289F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {6.2346F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {6.2662F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {6.2376F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {6.3121F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {6.3111F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {6.2966F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 0}, {4.0731F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 1}, {0.401F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 2}, {4.3330F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 3}, {4.1692F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 4}, {4.1068F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 5}, {4.0759F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 6}, {4.0300F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 7}, {4.0672F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 8}, {4.0210F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 9}, {4.0127F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 10}, {4.0053F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 11}, {4.0246F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 12}, {4.0048F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 13}, {4.0515F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 14}, {4.0403F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::A1, /* ZCZ */ 15}, {4.0705F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {10.5225F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {1.000F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {12.9001F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {12.1264F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {11.6373F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {11.6373F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {11.2891F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {10.9163F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {11.0426F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {10.7587F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {10.8139F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {10.4638F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {10.5456F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {10.3999F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {6.2438F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {0.688F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {7.4611F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {6.9263F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {6.7779F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {6.4315F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {6.3594F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {6.3084F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {6.3001F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {6.2948F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {6.1942F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {6.1534F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {6.1750F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {6.2394F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {6.2307F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {6.2160F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 0}, {4.0668F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 1}, {0.402F, /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 2}, {4.3706F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 3}, {4.1397F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 4}, {4.1186F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 5}, {4.0467F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 6}, {4.0095F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 7}, {4.0521F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 8}, {4.0133F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 9}, {4.0223F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 10}, {3.9973F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 11}, {3.9999F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 12}, {4.0500F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 13}, {4.0393F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 14}, {4.0166F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::A2, /* ZCZ */ 15}, {4.0609F, /* combine symbols */ true, 12}, th_flag::green},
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
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  {10.6289F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  {17.1138F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  {14.3702F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  {13.4205F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  {12.4145F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  {11.9177F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  {12.0082F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  {11.5789F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  {11.3766F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, {11.1960F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, {10.9126F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, {10.8991F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, {10.8900F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, {10.6994F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, {10.8740F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  {6.2525F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  {7.5165F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  {6.8081F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  {6.5942F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  {6.5131F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  {6.3926F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  {6.4094F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  {6.2791F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  {6.2422F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, {6.2574F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, {6.2085F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, {6.2229F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, {6.2567F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, {6.2938F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, {6.2809F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 0},  {4.1014F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 2},  {4.3476F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 3},  {4.1819F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 4},  {4.1103F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 5},  {4.0862F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 6},  {4.0716F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 7},  {4.0599F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 8},  {4.0656F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 9},  {4.0701F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 10}, {4.0833F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 11}, {4.0376F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 12}, {4.0378F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 13}, {4.0647F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 14}, {4.1042F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz15, prach_format_type::B4, /* ZCZ */ 15}, {4.1506F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  {10.6289F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  {17.1135F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  {14.3705F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  {13.4196F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  {12.4141F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  {11.9177F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  {12.0078F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  {11.5792F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  {11.3771F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, {11.1962F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, {10.9126F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, {10.8983F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, {10.8901F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, {10.6990F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, {10.8740F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  {6.2522F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  {7.5167F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  {6.8080F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  {6.5937F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  {6.5130F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  {6.3931F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  {6.4094F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  {6.2791F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  {6.2422F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, {6.2571F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, {6.2085F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, {6.2227F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, {6.2567F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, {6.2938F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, {6.2809F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 0},  {4.1015F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 1},  {std::numeric_limits<float>::quiet_NaN(), /* combine symbols */ true, 12}, th_flag::red},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 2},  {4.3476F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 3},  {4.1819F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 4},  {4.1104F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 5},  {4.0862F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 6},  {4.0717F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 7},  {4.0599F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 8},  {4.0654F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 9},  {4.0703F, /* combine symbols */ true, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 10}, {4.0833F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 11}, {4.0376F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 12}, {4.0378F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 13}, {4.0647F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 14}, {4.1039F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz30, prach_format_type::B4, /* ZCZ */ 15}, {4.1506F, /* combine symbols */ true, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {2.4237F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {2.5592F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {2.4498F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {2.4196F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {2.4009F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {2.3705F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {2.3787F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {2.3747F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {2.3868F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {2.3799F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {2.3994F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {2.3803F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {2.3945F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {2.3985F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {2.4111F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 1, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {2.4259F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {1.9225F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {1.9562F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {1.9092F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {1.8747F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {1.8938F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {1.8786F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {1.8794F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {1.8846F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {1.8873F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {1.8908F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {1.8951F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {1.8990F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {1.9073F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {1.9035F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {1.9191F, /* combine symbols */ false, 12}, th_flag::orange},
    {{/* nof_rx_ports */ 2, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {1.9218F, /* combine symbols */ false, 12}, th_flag::green},
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 0}, {4.1014F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 1}, {0.404F, /* combine symbols */ true, 12}, th_flag::red}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 2}, {4.3477F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 3}, {4.1819F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 4}, {4.1104F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 5}, {4.0861F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 6}, {4.0716F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 7}, {4.0601F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 8}, {4.0654F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 9}, {4.0703F, /* combine symbols */ true, 12}, th_flag::orange}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 10}, {4.0834F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 11}, {4.0378F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 12}, {4.0376F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 13}, {4.0645F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 14}, {4.1041F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
    {{/* nof_rx_ports */ 4, prach_subcarrier_spacing::kHz120, prach_format_type::B4, /* ZCZ */ 15}, {4.1507F, /* combine symbols */ true, 12}, th_flag::green}, // provisional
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
