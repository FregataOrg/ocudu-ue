// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/cmdline/console_writer.h"
#include "apps/services/console_metrics/commands/console_metrics_cmdline_commands.h"
#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/metrics/metrics_config.h"
#include "apps/services/metrics/metrics_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#include <memory>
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
/// \c config carries the producer and the consumers the commands read from.
struct console_metrics_service {
  metrics_config config;
  /// Prints the metrics once, as totals since the application started.
  std::unique_ptr<cmdline_command> report_command;
  /// Repaints them in place until typed again, counting from when it opened.
  std::unique_ptr<cmdline_command> watch_command;
};

/// \brief Builds a producer, a snapshot store, a printer and the two commands that read them.
///
/// Every field is empty when \c cfg.sections is.
///
/// \param notifier where the producer publishes. Reaches the metrics manager built from \c config.
/// \param console_exec the console's context, the only one \p writer may be written from. The
///                      consumers are handled there.
/// \param writer where the watch keeps its block.
console_metrics_service create_console_metrics_service(console_metrics_service_config cfg,
                                                       metrics_notifier&              notifier,
                                                       task_executor&                 console_exec,
                                                       console_writer&                writer);

/// \brief Builds the service and adds its pieces to \p app_metrics and \p commands.
///
/// Call before the metrics manager, which consumes \p app_metrics when built. Does nothing when
/// \p sections is empty.
void add_console_metrics_to_app(std::vector<metrics_config>&                   app_metrics,
                                std::vector<std::unique_ptr<cmdline_command>>& commands,
                                std::vector<metric_section>                    sections,
                                metrics_notifier&                              notifier,
                                task_executor&                                 console_exec,
                                console_writer&                                writer);

} // namespace app_services
} // namespace ocudu
