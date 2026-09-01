// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/helpers/logger/logger_appconfig.h"
#include "apps/services/app_execution_metrics/executor_metrics_manager.h"
#include "ocudu/support/signal_observer.h"
#include "CLI/CLI11.hpp"

namespace ocudu {
namespace app_services {

/// Base application that offers the basic features of an application.
class base_application
{
public:
  base_application(std::string_view app_name_, std::string cli_description_);

  ~base_application();

  /// Returns the CLI application.
  const CLI::App& cli() const { return *app_cli; }
  CLI::App&       cli() { return *app_cli; }

  /// Returns the cleanup dispatcher.
  signal_dispatcher& cleanup_dispatcher() { return cleanup_sig_dispatcher; }

  /// Configures the CLI11 generic arguments.
  void configure_cli11_generic_args();

  /// Parses the given arguments and returns zero on success, or an error code on failure.
  int parse_args(int argc, char** argv);

  /// Creates the log sink for the given file name.
  void create_log_sink(const std::string& filename) const;

  // Registers the common application logs.
  void register_common_app_logs(const logger_appconfig&            log_cfg,
                                std::string_view                   app_logger_name,
                                span<const std::string>            lib_channel_ids,
                                const app_helpers::metrics_config& metrics_cfg) const;

  /// Returns if the application is running.
  bool is_running() const { return is_app_running; }

  /// Blocks the calling thread until the application is requested to stop (e.g. SIGINT/SIGTERM).
  void run_until_stopped(std::string_view        log_filename,
                         ocudulog::basic_logger& logger,
                         ocudulog::basic_levels  all_level,
                         bool                    flush_app_banner);

private:
  /// Implementation for the interrupt signal handler.
  static void interrupt_signal_handler(int);

  /// Implementation for the cleanup signal handler.
  static void cleanup_signal_handler(int signal);

  /// Implementation for the application error report handler.
  static void app_error_report_handler();

  std::string               app_name;
  std::unique_ptr<CLI::App> app_cli;
  std::string               config_file;
  signal_dispatcher         cleanup_sig_dispatcher;
  static std::atomic<bool>  is_app_running; // static: signal handlers are plain C fn pointers, can't bind to `this`
  static base_application*  instance;       // trampoline target for the static handlers above
};

} // namespace app_services
} // namespace ocudu
