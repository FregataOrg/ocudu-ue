// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ocudu {
namespace app_services {

/// \brief What a metric's value means, and so whether a view can zero it.
///
/// Defaults to \c gauge: an unclassified metric shown whole is merely less useful, while one shown
/// as a difference could read "0 UEs connected" with three connected.
enum class console_metric_type {
  /// How many there are now, e.g. UEs connected. Independent of when somebody started looking.
  gauge,
  /// How many there have been, only ever rising, e.g. grants scheduled.
  cumulative
};

/// One named number within a section.
struct console_metric {
  std::string         label;
  uint64_t            value = 0;
  console_metric_type type  = console_metric_type::gauge;
};

/// \brief A titled block of metrics, contributed by the component that owns them.
///
/// \c sample returns values rather than text, so one list renders as totals or as totals beside
/// their change per period.
///
/// \note Samplers must be thread-safe: the producer runs them on the metrics executor, and a
/// command runs them on the console context. Strand-owned state must be published into an atomic,
/// not reached into.
struct metric_section {
  /// The unit that contributed this section, e.g. "cu-cp". What the commands filter on.
  std::string                                  unit;
  std::string                                  title;
  std::function<std::vector<console_metric>()> sample;
  /// \brief Why there is nothing to sample, e.g. the metrics layer that feeds it being disabled.
  ///
  /// Empty when there is something to sample. Printed in place of the metrics, and \c sample is not
  /// called: a layer nobody enabled reads as unmeasured rather than as a row of zeros.
  std::string unavailable;
};

/// One section as it stood at a moment, with what each metric did in the period before.
struct metrics_snapshot_section {
  struct row {
    std::string         label;
    uint64_t            value  = 0;
    int64_t             change = 0;
    console_metric_type type   = console_metric_type::gauge;
  };
  std::string      unit;
  std::string      title;
  std::vector<row> rows;
  /// Why the section has no rows. See \ref metric_section::unavailable.
  std::string unavailable;
};

/// Every section as of one collection period.
struct metrics_snapshot {
  std::vector<metrics_snapshot_section> sections;
  std::chrono::steady_clock::time_point taken{};
};

/// \brief Where a command reads from while collection is running.
///
/// The collector samples once per period and keeps the result here, so answering costs a copy.
class metrics_snapshot_source
{
public:
  virtual ~metrics_snapshot_source() = default;

  /// The most recent snapshot, or nothing if collection is disabled or has not run yet.
  virtual std::optional<metrics_snapshot> latest() const = 0;
};

/// Renders \p sections as totals: a title, then its metrics indented beneath.
///
/// \param unit_filter when given, only sections whose unit starts with it, ignoring case. Numbers
/// align across what is rendered, so a filtered report is as narrow as it can be.
std::string render_console_metrics(const std::vector<metric_section>& sections, std::string_view unit_filter = {});

/// Renders a collected \p snapshot in the same shape, with the change column.
std::string render_console_metrics(const metrics_snapshot& snapshot, std::string_view unit_filter = {});

/// Whether \p unit starts with \p filter, ignoring case. An empty filter matches every unit.
bool unit_matches(std::string_view unit, std::string_view filter);

/// The units in \p sections, without repeats and in order.
std::vector<std::string> units_of(const std::vector<metric_section>& sections);

} // namespace app_services
} // namespace ocudu
