// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "metric_schema.h"
#include <string>
#include <vector>

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// Receives one finished log line.
using line_sink = void (*)(void* ctx, std::string_view line);

/// Renders the log lines produced by \c node for the metrics held in \c obj, passing each to \c sink.
void render_log(const schema_node& node, const void* obj, void* ctx, line_sink sink);

/// Renders the log lines produced by \c node for the metrics held in \c metrics, passing each to \c sink.
template <typename T>
void render_log(const schema_node& node, const T& metrics, void* ctx, line_sink sink)
{
  render_log(node, static_cast<const void*>(&metrics), ctx, sink);
}

/// Renders the log lines produced by \c node for the metrics held in \c obj.
std::vector<std::string> render_log(const schema_node& node, const void* obj);

/// Renders the log lines produced by \c node for the metrics held in \c metrics.
template <typename T>
std::vector<std::string> render_log(const schema_node& node, const T& metrics)
{
  return render_log(node, static_cast<const void*>(&metrics));
}

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
