// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "mac_schema.h"
#include "ocudu/mac/mac_metrics.h"

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

using latency_report = mac_dl_cell_metric_report::latency_report;

namespace {

double latency_average_us(const latency_report& report)
{
  return static_cast<double>(report.average.count()) / 1000.0;
}

double latency_min_us(const latency_report& report)
{
  return static_cast<double>(report.min.count()) / 1000.0;
}

double latency_max_us(const latency_report& report)
{
  return static_cast<double>(report.max.count()) / 1000.0;
}

int64_t cell_slot_duration_us(const mac_dl_cell_metric_report& report)
{
  return std::chrono::duration_cast<std::chrono::microseconds>(report.slot_duration).count();
}

double cell_average_latency_us(const mac_dl_cell_metric_report& report)
{
  return latency_average_us(report.wall_clock_latency);
}

double cell_min_latency_us(const mac_dl_cell_metric_report& report)
{
  return latency_min_us(report.wall_clock_latency);
}

double cell_max_latency_us(const mac_dl_cell_metric_report& report)
{
  return latency_max_us(report.wall_clock_latency);
}

double cell_cpu_usage_percent(const mac_dl_cell_metric_report& report)
{
  const double period_ns = static_cast<double>((report.slot_duration * report.nof_slots).count());
  if (period_ns <= 0.0) {
    return 0.0;
  }
  return 100.0 * static_cast<double>(report.wall_clock_latency.average.count()) / period_ns;
}

constexpr auto latency_fields = to_array<field_descriptor>(
    {derived_metric<&latency_average_us>("average_latency_us",
                                         "Mean latency over the report period.",
                                         metric_unit::usec),
     derived_metric<&latency_min_us>("min_latency_us",
                                     "Lowest latency observed over the report period.",
                                     metric_unit::usec),
     derived_metric<&latency_max_us>("max_latency_us",
                                     "Highest latency observed over the report period.",
                                     metric_unit::usec),
     metric<&latency_report::max_slot>("max_latency_slot", "Slot the highest latency was observed at.")
         .with_source("max_slot")});

/// Shared by every latency report a MAC cell holds; the path of each is composed from its child edge.
constexpr auto latency_node =
    make_node("ocudu::mac_dl_cell_metric_report::latency_report").logged_inline().with_fields(latency_fields);

constexpr auto cell_fields = to_array<field_descriptor>(
    {metric<&mac_dl_cell_metric_report::pci>("pci", "Physical cell id.").as_key(),
     metric<&mac_dl_cell_metric_report::start_slot>("start_slot", "First slot of the report period."),
     metric<&mac_dl_cell_metric_report::nof_slots>("nof_slots", "Number of slots in the report period."),
     derived_metric<&cell_slot_duration_us>("slot_duration_us", "Duration of a slot.", metric_unit::usec),
     metric<&mac_dl_cell_metric_report::count_voluntary_context_switches>("nof_voluntary_context_switches",
                                                                          "Number of voluntary context switches.")
         .with_source("count_voluntary_context_switches"),
     metric<&mac_dl_cell_metric_report::count_involuntary_context_switches>("nof_involuntary_context_switches",
                                                                            "Number of involuntary context switches.")
         .with_source("count_involuntary_context_switches"),
     metric<&mac_dl_cell_metric_report::cell_deactivated>("cell_deactivated",
                                                          "Whether the cell was marked for deactivation."),
     // The three latency metrics below and cpu_usage_percent repeat what the wall_clock_latency child
     // reports, so that consumers written against the previous JSON keys keep working.
     derived_metric<&cell_average_latency_us>("average_latency_us",
                                              "Mean MAC slot indication handling latency. Duplicates "
                                              "wall_clock_latency.average_latency_us.",
                                              metric_unit::usec),
     derived_metric<&cell_min_latency_us>("min_latency_us",
                                          "Lowest MAC slot indication handling latency. Duplicates "
                                          "wall_clock_latency.min_latency_us.",
                                          metric_unit::usec),
     derived_metric<&cell_max_latency_us>("max_latency_us",
                                          "Highest MAC slot indication handling latency. Duplicates "
                                          "wall_clock_latency.max_latency_us.",
                                          metric_unit::usec),
     derived_metric<&cell_cpu_usage_percent>("cpu_usage_percent",
                                             "Share of the report period spent handling slot indications.",
                                             metric_unit::percent)});

constexpr auto cell_children = to_array<schema_child>(
    {single_child<&mac_dl_cell_metric_report::wall_clock_latency>("wall_clock_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::sched_latency>("sched_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::dl_tti_req_latency>("dl_tti_req_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::tx_data_req_latency>("tx_data_req_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::ul_tti_req_latency>("ul_tti_req_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::slot_ind_dequeue_latency>("slot_ind_dequeue_latency", latency_node),
     single_child<&mac_dl_cell_metric_report::slot_ind_msg_time_diff>("slot_ind_msg_time_diff", latency_node)});

constexpr auto cell_node = make_node("ocudu::mac_dl_cell_metric_report")
                               .logged_as_line("MAC cell")
                               .with_fields(cell_fields)
                               .with_children(cell_children);

constexpr auto dl_children = to_array<schema_child>({array_child<&mac_dl_metric_report::cells>("dl", cell_node)});

constexpr auto dl_node = make_node("ocudu::mac_dl_metric_report").not_logged().with_children(dl_children);

} // namespace

const schema_node& metrics_schema::mac_dl_schema()
{
  return dl_node;
}
