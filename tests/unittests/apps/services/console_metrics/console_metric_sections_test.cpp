// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/console_metrics/console_metric_sections.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace app_services;

namespace {

/// A section whose sampler returns \p metric_values and records that it ran.
metric_section
make_section(std::string unit, std::string title, std::vector<console_metric> metric_values, bool* sampled = nullptr)
{
  metric_section section;
  section.unit   = std::move(unit);
  section.title  = std::move(title);
  section.sample = [metric_values = std::move(metric_values), sampled]() {
    if (sampled != nullptr) {
      *sampled = true;
    }
    return metric_values;
  };
  return section;
}

/// The column \p value starts at on the line holding \p label, for comparing alignment across rows.
std::size_t value_column(const std::string& report, std::string_view label, std::string_view value)
{
  const std::size_t line  = report.find(label);
  const std::size_t start = report.find(value, line + label.size());
  const std::size_t bol   = report.rfind('\n', line);
  return start - (bol == std::string::npos ? 0 : bol + 1);
}

} // namespace

// -- unit_matches -------------------------------------------------------------------------------

TEST(unit_matches_test, empty_filter_matches_every_unit)
{
  ASSERT_TRUE(unit_matches("cu-cp", ""));
  ASSERT_TRUE(unit_matches("", ""));
}

TEST(unit_matches_test, matches_a_prefix_not_a_substring)
{
  ASSERT_TRUE(unit_matches("cu-cp", "cu"));
  ASSERT_TRUE(unit_matches("cu-cp", "cu-cp"));
  // "cp" appears in "cu-cp" but not at the front.
  ASSERT_FALSE(unit_matches("cu-cp", "cp"));
}

TEST(unit_matches_test, ignores_case_on_both_sides)
{
  ASSERT_TRUE(unit_matches("cu-cp", "CU"));
  ASSERT_TRUE(unit_matches("CU-CP", "cu"));
  ASSERT_TRUE(unit_matches("Cu-Cp", "cU-cP"));
}

TEST(unit_matches_test, a_filter_longer_than_the_unit_never_matches)
{
  ASSERT_FALSE(unit_matches("cu", "cu-cp"));
  ASSERT_FALSE(unit_matches("", "du"));
}

TEST(unit_matches_test, rejects_a_different_unit)
{
  ASSERT_FALSE(unit_matches("du", "cu"));
}

// -- units_of -----------------------------------------------------------------------------------

TEST(units_of_test, keeps_first_appearance_order_and_drops_repeats)
{
  const std::vector<metric_section> sections = {make_section("du", "DU", {}),
                                                make_section("cu-cp", "CU-CP", {}),
                                                make_section("du", "DU again", {}),
                                                make_section("cu-up", "CU-UP", {})};

  ASSERT_EQ(units_of(sections), (std::vector<std::string>{"du", "cu-cp", "cu-up"}));
}

TEST(units_of_test, no_sections_no_units)
{
  ASSERT_TRUE(units_of({}).empty());
}

// -- render_console_metrics, sampled -------------------------------------------------------------------

TEST(render_sections_test, renders_a_title_and_its_metrics_beneath)
{
  const std::vector<metric_section> sections = {make_section("cu-cp", "T", {{"a", 5}})};

  ASSERT_EQ(render_console_metrics(sections), "T\n  a   5\n");
}

TEST(render_sections_test, no_sections_render_to_nothing)
{
  ASSERT_TRUE(render_console_metrics(std::vector<metric_section>{}).empty());
}

TEST(render_sections_test, numbers_line_up_across_sections_not_only_within_one)
{
  const std::vector<metric_section> sections = {make_section("cu-cp", "CU-CP", {{"ues", 3}}),
                                                make_section("du", "DU", {{"a-much-longer-label", 7}})};

  const std::string report = render_console_metrics(sections);

  // The longest label anywhere sets the width, so the short section is padded to match.
  ASSERT_EQ(value_column(report, "ues", "3"), value_column(report, "a-much-longer-label", "7"));
}

TEST(render_sections_test, an_unavailable_section_prints_the_reason_and_is_never_sampled)
{
  bool           sampled = false;
  metric_section section = make_section("du", "T", {{"a", 5}}, &sampled);
  section.unavailable    = "scheduler metrics disabled";

  const std::string report = render_console_metrics({section});

  ASSERT_EQ(report, "T\n  scheduler metrics disabled\n");
  ASSERT_FALSE(sampled) << "a section that says why it has nothing must not be sampled";
}

TEST(render_sections_test, a_filter_keeps_only_matching_sections)
{
  bool sampled_du = false;

  const std::vector<metric_section> sections = {make_section("cu-cp", "CU-CP", {{"ues", 3}}),
                                                make_section("du", "DU", {{"cells", 1}}, &sampled_du)};

  const std::string report = render_console_metrics(sections, "cu");

  ASSERT_NE(report.find("CU-CP"), std::string::npos);
  ASSERT_EQ(report.find("DU"), std::string::npos);
  ASSERT_FALSE(sampled_du) << "a filtered-out section must not be sampled";
}

TEST(render_sections_test, a_filtered_report_is_as_narrow_as_what_it_shows)
{
  const std::vector<metric_section> sections = {make_section("cu-cp", "CU-CP", {{"ues", 3}}),
                                                make_section("du", "DU", {{"a-much-longer-label", 7}})};

  const std::size_t whole    = value_column(render_console_metrics(sections), "ues", "3");
  const std::size_t filtered = value_column(render_console_metrics(sections, "cu-cp"), "ues", "3");

  ASSERT_LT(filtered, whole) << "the widest label of a section nobody asked for must not pad this one";
}

// -- render_console_metrics, collected -----------------------------------------------------------------

namespace {

metrics_snapshot make_snapshot(std::vector<metrics_snapshot_section> sections)
{
  metrics_snapshot snapshot;
  snapshot.sections = std::move(sections);
  snapshot.taken    = std::chrono::steady_clock::now();
  return snapshot;
}

} // namespace

TEST(render_snapshot_test, shows_the_change_of_each_metric_with_its_sign)
{
  const metrics_snapshot snapshot = make_snapshot({{"cu-cp", "CU-CP", {{"up", 10, 4}, {"down", 2, -3}}, {}}});

  const std::string report = render_console_metrics(snapshot);

  ASSERT_NE(report.find("+4"), std::string::npos) << "a rise is signed, so it reads as a change";
  ASSERT_NE(report.find("-3"), std::string::npos);
}

TEST(render_snapshot_test, a_still_metric_reads_as_no_change_rather_than_blank)
{
  const metrics_snapshot snapshot = make_snapshot({{"cu-cp", "CU-CP", {{"ues", 3, 0}}, {}}});

  ASSERT_NE(render_console_metrics(snapshot).find("+0"), std::string::npos);
}

TEST(render_snapshot_test, numbers_line_up_across_sections)
{
  const metrics_snapshot snapshot =
      make_snapshot({{"cu-cp", "CU-CP", {{"ues", 3, 0}}, {}}, {"du", "DU", {{"a-much-longer-label", 7, 0}}, {}}});

  const std::string report = render_console_metrics(snapshot);

  ASSERT_EQ(value_column(report, "ues", "3"), value_column(report, "a-much-longer-label", "7"));
}

TEST(render_snapshot_test, an_unavailable_section_prints_the_reason_in_place_of_its_rows)
{
  const metrics_snapshot snapshot = make_snapshot({{"du", "T", {{"a", 5, 1}}, "scheduler metrics disabled"}});

  ASSERT_EQ(render_console_metrics(snapshot), "T\n  scheduler metrics disabled\n");
}

TEST(render_snapshot_test, a_filter_keeps_only_matching_sections)
{
  const metrics_snapshot snapshot =
      make_snapshot({{"cu-cp", "CU-CP", {{"ues", 3, 0}}, {}}, {"du", "DU", {{"cells", 1, 0}}, {}}});

  const std::string report = render_console_metrics(snapshot, "du");

  ASSERT_NE(report.find("cells"), std::string::npos);
  ASSERT_EQ(report.find("ues"), std::string::npos);
}
