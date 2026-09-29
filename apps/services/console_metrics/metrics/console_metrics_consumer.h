// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/metrics/console_metrics.h"
#include "apps/services/metrics/metrics_consumer.h"
#include <optional>

namespace ocudu {
namespace app_services {

/// \brief Keeps the most recent snapshot, for a command to answer from.
///
/// Written when a report arrives and read when a command runs, both on the console's context.
class console_metrics_snapshot_consumer final : public metrics_consumer, public metrics_snapshot_source
{
public:
  void handle_metric(const metrics_set& metric) override
  {
    const auto& snap = static_cast<const console_metrics_set&>(metric);

    metrics_snapshot next;
    next.taken    = std::chrono::steady_clock::now();
    next.sections = snap.blocks();
    held          = std::move(next);
  }

  std::optional<metrics_snapshot> latest() const override { return held; }

private:
  std::optional<metrics_snapshot> held;
};

} // namespace app_services
} // namespace ocudu
