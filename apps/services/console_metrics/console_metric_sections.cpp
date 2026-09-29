// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/services/console_metrics/console_metric_sections.h"
#include <algorithm>
#include <cctype>
#include <fmt/format.h>

using namespace ocudu;
using namespace app_services;

namespace {

/// Wide enough for the longest label across every section, so the numbers line up down the whole
/// report rather than only within a section.
template <typename Rows>
std::size_t label_width(const std::vector<Rows>& sections)
{
  std::size_t width = 0;
  for (const auto& section : sections) {
    for (const auto& row : section) {
      width = std::max(width, row.label.size());
    }
  }
  return width;
}

} // namespace

bool app_services::unit_matches(std::string_view unit, std::string_view filter)
{
  if (filter.size() > unit.size()) {
    return false;
  }
  const auto fold = [](char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); };
  return std::equal(filter.begin(), filter.end(), unit.begin(), [&fold](char a, char b) { return fold(a) == fold(b); });
}

std::vector<std::string> app_services::units_of(const std::vector<metric_section>& sections)
{
  std::vector<std::string> units;
  for (const metric_section& section : sections) {
    if (std::find(units.begin(), units.end(), section.unit) == units.end()) {
      units.push_back(section.unit);
    }
  }
  return units;
}

std::string app_services::render_console_metrics(const std::vector<metric_section>& sections,
                                                 std::string_view                   unit_filter)
{
  std::vector<const metric_section*>       shown;
  std::vector<std::vector<console_metric>> rows;
  for (const metric_section& section : sections) {
    if (unit_matches(section.unit, unit_filter)) {
      shown.push_back(&section);
      rows.push_back(section.unavailable.empty() ? section.sample() : std::vector<console_metric>{});
    }
  }

  const std::size_t width = label_width(rows);
  std::string       out;
  for (std::size_t i = 0; i != shown.size(); ++i) {
    out += fmt::format("{}\n", shown[i]->title);
    if (not shown[i]->unavailable.empty()) {
      out += fmt::format("  {}\n", shown[i]->unavailable);
      continue;
    }
    for (const console_metric& metric_value : rows[i]) {
      out += fmt::format("  {:<{}}   {}\n", metric_value.label, width, metric_value.value);
    }
  }
  return out;
}

std::string app_services::render_console_metrics(const metrics_snapshot& snapshot, std::string_view unit_filter)
{
  std::vector<const metrics_snapshot_section*>            shown;
  std::vector<std::vector<metrics_snapshot_section::row>> rows;
  for (const metrics_snapshot_section& section : snapshot.sections) {
    if (unit_matches(section.unit, unit_filter)) {
      shown.push_back(&section);
      rows.push_back(section.rows);
    }
  }

  const std::size_t width = label_width(rows);
  std::string       out;
  for (const metrics_snapshot_section* section : shown) {
    out += fmt::format("{}\n", section->title);
    if (not section->unavailable.empty()) {
      out += fmt::format("  {}\n", section->unavailable);
      continue;
    }
    for (const auto& row : section->rows) {
      out += fmt::format("  {:<{}}   {:<10} {:>+6}\n", row.label, width, row.value, row.change);
    }
  }
  return out;
}
