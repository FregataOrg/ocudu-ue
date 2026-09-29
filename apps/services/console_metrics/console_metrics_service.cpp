// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/services/console_metrics/console_metrics_service.h"
#include "apps/services/console_metrics/commands/console_metrics_cmdline_commands.h"
#include "apps/services/console_metrics/metrics/console_metrics_consumer.h"
#include "apps/services/console_metrics/metrics/console_metrics_producer.h"

using namespace ocudu;
using namespace app_services;

console_metrics_service app_services::create_console_metrics_service(console_metrics_service_config cfg,
                                                                     metrics_notifier&              notifier,
                                                                     task_executor&                 console_exec,
                                                                     console_writer&                writer)
{
  if (cfg.sections.empty()) {
    return {};
  }

  auto printer = std::make_unique<console_metrics_consumer>(writer);
  auto store   = std::make_unique<console_metrics_snapshot_consumer>();

  console_metrics_service out;
  out.report_command = std::make_unique<console_metrics_report_command>(cfg.sections, *store, writer);
  out.watch_command  = std::make_unique<console_metrics_watch_command>(units_of(cfg.sections), *printer, writer);

  out.config.metric_name = cfg.metric_name;
  out.config.producers.push_back(
      std::make_unique<console_metrics_producer>(cfg.metric_name, std::move(cfg.sections), notifier));
  out.config.consumers.push_back(std::move(printer));
  out.config.consumers.push_back(std::move(store));
  // Handled on the console's context, not the metrics one: that is the only context the terminal is
  // written from. The sample is copied because it outlives the call, and the stop token holds the
  // consumers alive until it has been handled.
  out.config.callback = [console = &console_exec](const metrics_set&      metric,
                                                  span<metrics_consumer*> consumers,
                                                  task_executor&,
                                                  ocudulog::basic_logger& logger,
                                                  stop_event_token        token) {
    console_metrics_set sample = static_cast<const console_metrics_set&>(metric);
    auto                paint  = [consumers, sample = std::move(sample), held = std::move(token)]() {
      for (metrics_consumer* consumer : consumers) {
        consumer->handle_metric(sample);
      }
    };
    if (not console->defer(std::move(paint))) {
      logger.error("Failed to dispatch the metric '{}'", metric.get_properties().name());
    }
  };

  return out;
}

void app_services::add_console_metrics_to_app(std::vector<metrics_config>&                   app_metrics,
                                              std::vector<std::unique_ptr<cmdline_command>>& commands,
                                              std::vector<metric_section>                    sections,
                                              metrics_notifier&                              notifier,
                                              task_executor&                                 console_exec,
                                              console_writer&                                writer)
{
  if (sections.empty()) {
    return;
  }

  console_metrics_service_config cfg;
  cfg.sections    = std::move(sections);
  cfg.metric_name = "console_metrics";

  console_metrics_service service = create_console_metrics_service(std::move(cfg), notifier, console_exec, writer);
  app_metrics.push_back(std::move(service.config));
  commands.push_back(std::move(service.report_command));
  commands.push_back(std::move(service.watch_command));
}
