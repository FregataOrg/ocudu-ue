// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "mac_metrics_consumers.h"
#include "apps/helpers/metrics/schema/du_high/mac_schema.h"
#include "apps/helpers/metrics/schema/log_renderer.h"

using namespace ocudu;
using namespace app_helpers;

void mac_metrics_consumer_log::handle_metric(const mac_dl_metric_report& report)
{
  metrics_schema::render_log(metrics_schema::mac_dl_schema(), report, &log_chan, [](void* ctx, std::string_view line) {
    (*static_cast<ocudulog::log_channel*>(ctx))("{}", line);
  });
}
