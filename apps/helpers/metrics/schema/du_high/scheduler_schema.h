// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../metric_schema.h"

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// Returns the schema of the MAC scheduler metrics.
const schema_node& scheduler_schema();

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
