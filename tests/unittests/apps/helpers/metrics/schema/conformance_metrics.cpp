// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "conformance_metrics.h"

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

namespace {

constexpr auto record_fields =
    to_array<field_descriptor>({metric<&conformance_record::index>("index", "Position of the record."),
                                metric<&conformance_record::label>("label", "Name of the record.")});

constexpr auto record_node =
    make_node("ocudu::app_helpers::metrics_schema::conformance_record").logged_inline().with_fields(record_fields);

constexpr auto conformance_fields = to_array<field_descriptor>(
    {metric<&conformance_metrics::pci>("pci", "Identifier forming the log line prefix.").as_key(),
     metric<&conformance_metrics::counter>("counter", "Unsigned integer rendered verbatim."),
     metric<&conformance_metrics::offset>("offset", "Signed integer rendered verbatim."),
     metric<&conformance_metrics::ratio_1>("ratio_1", "Value rendered with one decimal.")
         .with_display(display_format::fixed, 1),
     metric<&conformance_metrics::ratio_2>("ratio_2", "Value rendered with two decimals.")
         .with_display(display_format::fixed, 2),
     metric<&conformance_metrics::ratio_3>("ratio_3", "Value rendered with three decimals.")
         .with_display(display_format::fixed, 3),
     metric<&conformance_metrics::bitrate_bps>("bitrate_bps",
                                               "Value rendered in engineering notation.",
                                               metric_unit::bps)
         .with_display(display_format::eng_si),
     metric<&conformance_metrics::identifier>("identifier", "Value rendered in hexadecimal.")
         .with_display(display_format::hex),
     metric<&conformance_metrics::slot>("slot", "Slot rendered as SFN and slot index."),
     metric<&conformance_metrics::state>("state", "Enumerated value rendered as its name."),
     metric<&conformance_metrics::active>("active", "Boolean value."),
     metric<&conformance_metrics::occupancy_percent>("occupancy_percent",
                                                     "Value carrying a percent unit.",
                                                     metric_unit::percent),
     metric<&conformance_metrics::present_value>("present_value", "Optional value that has a value."),
     metric<&conformance_metrics::absent_omitted>("absent_omitted", "Optional value dropped from JSON when absent.")
         .when_absent(absent_policy::omit),
     metric<&conformance_metrics::absent_zeroed>("absent_zeroed", "Optional value zeroed in JSON when absent.")
         .when_absent(absent_policy::zero),
     metric<&conformance_metrics::absent_sentinel>("absent_sentinel",
                                                   "Optional value replaced by a sentinel in JSON when absent.")
         .when_absent(absent_policy::sentinel, -1),
     array_metric<&conformance_metrics::histogram>("histogram", "Sequence of scalars.")});

constexpr auto conformance_children =
    to_array<schema_child>({single_child<&conformance_metrics::single_record>("single_record", record_node),
                            array_child<&conformance_metrics::records>("records", record_node).gated_by_runtime()});

constexpr auto conformance_node = make_node("ocudu::app_helpers::metrics_schema::conformance_metrics")
                                      .logged_as_line("Conformance")
                                      .with_fields(conformance_fields)
                                      .with_children(conformance_children);

} // namespace

const schema_node& metrics_schema::conformance_schema()
{
  return conformance_node;
}

conformance_metrics metrics_schema::make_conformance_metrics()
{
  conformance_metrics metrics;

  metrics.pci               = 1;
  metrics.counter           = 4200;
  metrics.offset            = -17;
  metrics.ratio_1           = 1.25;
  metrics.ratio_2           = 1.25;
  metrics.ratio_3           = 1.25;
  metrics.bitrate_bps       = 14600000.0;
  metrics.identifier        = 0x4601;
  metrics.slot              = slot_point{1U, 34U};
  metrics.state             = "active";
  metrics.active            = true;
  metrics.occupancy_percent = 42.5;
  metrics.present_value     = 3.5F;
  metrics.absent_omitted    = std::nullopt;
  metrics.absent_zeroed     = std::nullopt;
  metrics.absent_sentinel   = std::nullopt;
  metrics.histogram         = {1, 2, 3, 4};
  metrics.records           = {{0, "first"}, {1, "second"}};
  metrics.single_record     = {7, "only"};

  return metrics;
}
