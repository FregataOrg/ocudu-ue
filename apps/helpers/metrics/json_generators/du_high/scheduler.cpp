// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "scheduler.h"
#include "apps/helpers/metrics/schema/du_high/scheduler_schema.h"
#include "apps/helpers/metrics/schema/json_renderer.h"
#include "helpers.h"
#include "ocudu/scheduler/scheduler_metrics.h"

using namespace ocudu;
using namespace app_helpers;
using namespace json_generators;

nlohmann::json ocudu::app_helpers::json_generators::generate(const scheduler_metrics_report& metrics)
{
  nlohmann::json json = metrics_schema::render_json(metrics_schema::scheduler_schema(), metrics);

  json["timestamp"] = get_time_stamp();

  return json;
}

std::string ocudu::app_helpers::json_generators::generate_string(const scheduler_metrics_report& metrics, int indent)
{
  return generate(metrics).dump(indent);
}
