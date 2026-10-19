// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/cmdline/console_writer.h"
#include "apps/services/console_metrics/metrics/console_metrics.h"
#include "apps/services/metrics/metrics_consumer.h"
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

namespace ocudu {
namespace app_services {

/// \brief Keeps the most recent snapshot, for a command to answer from.
///
/// Written when a report arrives and read when a command runs, both on the console's context.
class console_metrics_snapshot_consumer final : public metrics_consumer, public metrics_snapshot_source
{
public:
  void handle_metric(const metrics_set& metric) override
  {
    const auto& snap = static_cast<const console_metrics_set&>(metric);

    metrics_snapshot next;
    next.taken    = std::chrono::steady_clock::now();
    next.sections = snap.blocks();
    held          = std::move(next);
  }

  std::optional<metrics_snapshot> latest() const override { return held; }

private:
  std::optional<metrics_snapshot> held;
};

/// \brief Renders the metrics while the watch is on.
///
/// Runs on the console's context, with the commands and the line editor.
class console_metrics_consumer final : public metrics_consumer
{
public:
  explicit console_metrics_consumer(console_writer& writer_) : writer(writer_) {}

  void handle_metric(const metrics_set& metric) override
  {
    if (not watching_now) {
      return;
    }
    const auto&      snap = static_cast<const console_metrics_set&>(metric);
    metrics_snapshot snapshot{snap.blocks(), std::chrono::steady_clock::now()};
    subtract_baseline(snapshot);
    const std::string block = render_console_metrics(snapshot, unit_filter);

    // Kept at the bottom rather than appended: the terminal paints each block over the last, and
    // whatever writes in between lands above them both.
    writer.set_live_block(block);
  }

  bool watching() const { return watching_now; }

  /// \brief Starts watching \p unit, or stops if that is already what is being watched.
  ///
  /// Naming a different unit switches to it.
  ///
  /// \return whether watching is now on.
  bool toggle_watch(std::string_view unit = {})
  {
    const bool same = watching_now and unit_filter == unit;
    watching_now    = not same;
    unit_filter     = std::string(unit);
    if (watching_now) {
      start_from_here();
      // Above the repainted region, so it stays put while the block below it is rewritten.
      print_header();
      return true;
    }
    return false;
  }

  /// Stops watching, whatever unit was named.
  ///
  /// \return whether watching was on.
  bool stop_watch()
  {
    if (not watching_now) {
      return false;
    }
    watching_now = false;
    unit_filter.clear();
    // The block stops being kept, so what is on screen scrolls away like anything else.
    writer.set_live_block({});
    return true;
  }

private:
  void print_header()
  {
    // The blank line is the gap above the block, so the header reads as a heading rather than as
    // its first row.
    writer.write("Totals from the moment this view opened, and what each did in the last period:\n\n");
  }

  /// \brief Makes the next report the zero point for every total.
  ///
  /// A view opening hours into a run would otherwise start at whatever piled up by then. Gauges are
  /// left alone.
  void start_from_here() { baseline.clear(); }

  /// Subtracts the zero point from every total, taking it from this report if none was taken yet.
  void subtract_baseline(metrics_snapshot& snapshot)
  {
    if (baseline.empty()) {
      baseline.reserve(snapshot.sections.size());
      for (const metrics_snapshot_section& section : snapshot.sections) {
        std::vector<uint64_t> values;
        values.reserve(section.rows.size());
        for (const auto& row : section.rows) {
          values.push_back(row.value);
        }
        baseline.push_back(std::move(values));
      }
    }
    // Sections are fixed at registration, so a mismatch is not the report the baseline came from:
    // absolute totals beat a difference of unrelated numbers.
    if (baseline.size() != snapshot.sections.size()) {
      return;
    }
    for (std::size_t i = 0; i != snapshot.sections.size(); ++i) {
      std::vector<metrics_snapshot_section::row>& rows = snapshot.sections[i].rows;
      if (baseline[i].size() != rows.size()) {
        continue;
      }
      for (std::size_t j = 0; j != rows.size(); ++j) {
        if (rows[j].type == console_metric_type::cumulative) {
          rows[j].value -= std::min(rows[j].value, baseline[i][j]);
        }
      }
    }
  }

  console_writer&                    writer;
  std::string                        unit_filter;
  std::vector<std::vector<uint64_t>> baseline;
  bool                               watching_now = false;
};

} // namespace app_services
} // namespace ocudu
