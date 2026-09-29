// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/metrics/metrics_config.h"
#include "apps/services/metrics/metrics_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#include <string>

namespace ocudu {
namespace app_services {

/// Configuration of a console metrics service.
struct console_metrics_service_config {
  /// Sections to report, in the order they appear.
  std::vector<metric_section> sections;
  /// Name registered with the metrics manager. Must be unique among the application's metrics.
  std::string metric_name = "console_metrics";
};

/// \brief What one set of metric sections produces.
///
/// \c config carries the producer and the snapshot store it fills.
struct console_metrics_service {
  metrics_config config;
};

/// \brief Builds a producer and the snapshot store it fills.
///
/// Every field is empty when \c cfg.sections is.
///
/// \param notifier where the producer publishes. Reaches the metrics manager built from \c config.
/// \param console_exec the console's context, where each report is handled.
console_metrics_service create_console_metrics_service(console_metrics_service_config cfg,
                                                       metrics_notifier&              notifier,
                                                       task_executor&                 console_exec);

/// \brief Builds the service and adds its pieces to \p app_metrics.
///
/// Call before the metrics manager, which consumes \p app_metrics when built. Does nothing when
/// \p sections is empty.
void add_console_metrics_to_app(std::vector<metrics_config>& app_metrics,
                                std::vector<metric_section>  sections,
                                metrics_notifier&            notifier,
                                task_executor&               console_exec);

} // namespace app_services
} // namespace ocudu
