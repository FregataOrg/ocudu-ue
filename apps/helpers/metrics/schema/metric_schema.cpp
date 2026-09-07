// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "metric_schema.h"

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

std::string_view metrics_schema::to_suffix(metric_unit unit)
{
  switch (unit) {
    case metric_unit::bps:
      return "bps";
    case metric_unit::usec:
      return "usec";
    case metric_unit::nsec:
      return "nsec";
    case metric_unit::msec:
      return "ms";
    case metric_unit::seconds:
      return "s";
    case metric_unit::db:
      return "dB";
    case metric_unit::dbm:
      return "dBm";
    case metric_unit::percent:
      return "%";
    case metric_unit::bytes:
      return "B";
    default:
      break;
  }
  return {};
}

std::string_view metrics_schema::to_string(metric_unit unit)
{
  switch (unit) {
    case metric_unit::bps:
      return "bps";
    case metric_unit::usec:
      return "us";
    case metric_unit::nsec:
      return "ns";
    case metric_unit::msec:
      return "ms";
    case metric_unit::seconds:
      return "s";
    case metric_unit::db:
      return "dB";
    case metric_unit::dbm:
      return "dBm";
    case metric_unit::percent:
      return "percent";
    case metric_unit::slots:
      return "slots";
    case metric_unit::prbs:
      return "prbs";
    case metric_unit::bytes:
      return "bytes";
    default:
      break;
  }
  return "null";
}

std::string_view metrics_schema::to_string(display_format fmt)
{
  switch (fmt) {
    case display_format::fixed1:
      return "fixed1";
    case display_format::fixed2:
      return "fixed2";
    case display_format::fixed3:
      return "fixed3";
    case display_format::eng_si:
      return "eng_si";
    case display_format::hex:
      return "hex";
    case display_format::slot:
      return "slot";
    case display_format::enumeration:
      return "enum";
    case display_format::boolean:
      return "bool";
    default:
      break;
  }
  return "integer";
}

std::string_view metrics_schema::to_string(absent_policy policy)
{
  switch (policy) {
    case absent_policy::omit:
      return "omit";
    case absent_policy::zero:
      return "zero";
    case absent_policy::sentinel:
      return "sentinel";
    default:
      break;
  }
  return "never";
}

std::string_view metrics_schema::to_string(value_kind kind)
{
  switch (kind) {
    case value_kind::signed_integer:
      return "int64";
    case value_kind::floating_point:
      return "double";
    case value_kind::boolean:
      return "bool";
    case value_kind::string:
      return "string";
    case value_kind::slot:
      return "slot";
    default:
      break;
  }
  return "uint64";
}
