// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/instrumentation/traces/critical_traces.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/ocudu_assert.h"
#include "ocudu/support/tracing/event_tracing.h"
#include <string_view>

namespace ocudu {
namespace app_services {

/// \brief Application tracer service.
///
/// Manages opening/closing a trace file.
class application_tracer
{
  bool                    enabled            = false;
  bool                    trigger_on_warning = false;
  ocudulog::basic_logger* logger             = nullptr;

public:
  /// Enables the tracer using the given filename.
  void enable_tracer(std::string_view        file_name,
                     unsigned                split_after_n,
                     unsigned                event_trigger_n,
                     bool                    trigger_on_warning_,
                     ocudulog::basic_logger& logger_)
  {
    ocudu_assert(!enabled, "Tracer service already enabled");
    logger             = &logger_;
    enabled            = true;
    trigger_on_warning = trigger_on_warning_;
    logger_.info("Opening event tracer in file '{}' ...", file_name);
    open_trace_file(file_name, split_after_n, event_trigger_n);
    if (trigger_on_warning) {
      ocudulog::set_warning_trace_hook(&trigger_critical_trace_on_warning);
    }
    logger_.info("Event tracer opened successfully");
  }

  ~application_tracer()
  {
    if (enabled) {
      ocudu_assert(logger, "Invalid logger");
      if (trigger_on_warning) {
        ocudulog::set_warning_trace_hook(nullptr);
      }
      logger->info("Closing event tracer...");
      close_trace_file();
      logger->info("Event tracer closed successfully");
    }
  }
};

} // namespace app_services
} // namespace ocudu
