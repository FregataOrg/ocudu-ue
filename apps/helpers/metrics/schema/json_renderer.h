// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "external/nlohmann/json.hpp"
#include "metric_schema.h"

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// Renders the JSON object produced by \c node for the metrics held in \c obj.
nlohmann::json render_json(const schema_node& node, const void* obj);

/// Renders the JSON object produced by \c node for the metrics held in \c metrics.
template <typename T>
nlohmann::json render_json(const schema_node& node, const T& metrics)
{
  return render_json(node, static_cast<const void*>(&metrics));
}

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
