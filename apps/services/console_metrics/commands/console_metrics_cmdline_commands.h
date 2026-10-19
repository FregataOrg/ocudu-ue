// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/cmdline/cmdline_command.h"
#include "apps/services/cmdline/console_writer.h"
#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/console_metrics/metrics/console_metrics_consumer.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <memory>
#include <optional>
#include <string>

namespace ocudu {
namespace app_services {

// The two ways a set of metric sections is read.

/// Whether \p unit names something in \p units; an empty filter always does.
inline bool known_unit(std::string_view unit, const std::vector<std::string>& units)
{
  return unit.empty() or std::any_of(units.begin(), units.end(), [unit](const std::string& known) {
           return unit_matches(known, unit);
         });
}

/// The message for a filter that matches nothing, naming what could have been asked for instead.
inline std::string
unknown_unit_message(std::string_view cmd_name, std::string_view unit, const std::vector<std::string>& units)
{
  return fmt::format("'{}' has no metrics for '{}'. Available: {}.", cmd_name, unit, fmt::join(units, ", "));
}

/// How long ago a snapshot was taken, for reading rather than computing with.
inline std::string age_of(std::chrono::steady_clock::time_point when)
{
  const auto ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - when).count();
  if (ms < 1000) {
    return fmt::format("{} ms ago", ms);
  }
  return fmt::format("{}.{} s ago", ms / 1000, (ms % 1000) / 100);
}

/// Prints the metrics once: from the collector if it has run, by sampling if it has not.
class console_metrics_report_command final : public cmdline_command
{
public:
  console_metrics_report_command(std::vector<metric_section>    sections_,
                                 const metrics_snapshot_source& source_,
                                 console_writer&                writer_) :
    sections(std::move(sections_)), units(units_of(sections)), source(source_), writer(writer_)
  {
  }

  std::string_view get_name() const override { return "stats"; }
  std::string_view get_description() const override
  {
    return " [<unit>]: metrics, by the component that owns them; <unit> shows only that one";
  }

  void execute(span<const std::string> args) override
  {
    if (args.size() > 1) {
      writer.write(fmt::format("Usage: {} [<unit>]", get_name()));
      return;
    }
    const std::string unit = args.empty() ? std::string() : args.front();
    if (not known_unit(unit, units)) {
      writer.write(unknown_unit_message(get_name(), unit, units));
      return;
    }

    // The age is printed: under churn a total need not equal the sum of its parts, and a snapshot
    // passed off as current is worse than one that says how old it is.
    if (const std::optional<metrics_snapshot> snapshot = source.latest(); snapshot.has_value()) {
      writer.write(fmt::format("{}\ncollected {}", render_console_metrics(*snapshot, unit), age_of(snapshot->taken)));
      return;
    }
    writer.write(fmt::format("{}\nsampled now; no collection running", render_console_metrics(sections, unit)));
  }

private:
  std::vector<metric_section>    sections;
  std::vector<std::string>       units;
  const metrics_snapshot_source& source;
  console_writer&                writer;
};

class console_metrics_watch_command final : public cmdline_command, public continuous_printer
{
public:
  console_metrics_watch_command(std::vector<std::string>  units_,
                                console_metrics_consumer& printer_,
                                console_writer&           writer_) :
    units(std::move(units_)), printer(printer_), writer(writer_)
  {
  }

  std::string_view get_name() const override { return "watch"; }
  std::string_view get_description() const override
  {
    return " [<unit>]: metrics repainted in place, counting from now; type it again to stop";
  }

  // See interface for documentation.
  continuous_printer* get_continuous_printer() override { return this; }

  // See interface for documentation.
  bool is_printing() const override { return printer.watching(); }

  // See interface for documentation.
  void stop_printing() override
  {
    // Not toggle_watch: an empty unit reads as a different one there, so it would switch, not stop.
    printer.stop_watch();
  }

  void execute(span<const std::string> args) override
  {
    if (args.size() > 1) {
      writer.write(fmt::format("Usage: {} [<unit>]", get_name()));
      return;
    }
    const std::string unit = args.empty() ? std::string() : args.front();
    if (not known_unit(unit, units)) {
      writer.write(unknown_unit_message(get_name(), unit, units));
      return;
    }
    // The printer says what is on screen either way: it heads its own columns, and clearing its
    // block ends the view.
    printer.toggle_watch(unit);
  }

private:
  std::vector<std::string>  units;
  console_metrics_consumer& printer;
  console_writer&           writer;
};

} // namespace app_services
} // namespace ocudu
