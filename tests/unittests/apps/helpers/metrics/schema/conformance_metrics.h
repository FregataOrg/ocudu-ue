// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "apps/helpers/metrics/schema/metric_schema.h"
#include <optional>
#include <vector>

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// Record nested inside the conformance metrics.
struct conformance_record {
  unsigned         index;
  std::string_view label;
};

/// \brief Metrics exercising every rendering the schema supports.
///
/// Every display format, absent value policy and cardinality appears exactly once, so the rendered
/// artifacts pin the behaviour of the renderers rather than that of any particular metrics domain.
struct conformance_metrics {
  unsigned                        pci;
  uint64_t                        counter;
  int64_t                         offset;
  double                          ratio_1;
  double                          ratio_2;
  double                          ratio_3;
  double                          bitrate_bps;
  uint64_t                        identifier;
  slot_point                      slot;
  std::string_view                state;
  bool                            active;
  double                          occupancy_percent;
  std::optional<float>            present_value;
  std::optional<float>            absent_omitted;
  std::optional<float>            absent_zeroed;
  std::optional<int>              absent_sentinel;
  std::vector<unsigned>           histogram;
  std::vector<conformance_record> records;
  conformance_record              single_record;
};

/// Returns the schema of the conformance metrics.
const schema_node& conformance_schema();

/// Returns conformance metrics populated with the values the checked-in artifacts were rendered from.
conformance_metrics make_conformance_metrics();

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
