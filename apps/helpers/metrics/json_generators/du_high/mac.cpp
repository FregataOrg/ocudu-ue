// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "mac.h"
#include "apps/helpers/metrics/schema/du_high/mac_schema.h"
#include "apps/helpers/metrics/schema/json_renderer.h"
#include "ocudu/mac/mac_metrics.h"

using namespace ocudu;
using namespace app_helpers;
using namespace json_generators;

nlohmann::json ocudu::app_helpers::json_generators::generate(const mac_dl_metric_report& metrics)
{
  if (metrics.cells.empty()) {
    return {};
  }

  return metrics_schema::render_json(metrics_schema::mac_dl_schema(), metrics);
}
