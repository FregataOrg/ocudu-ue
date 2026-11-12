// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "cmdline_command.h"
#include "console_writer.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/logger.h"
#include <memory>
#include <string>
#include <string_view>

namespace ocudu {

class io_broker;
class task_executor;

namespace app_services {

/// Command-line service configuration.
struct cmdline_config {
  std::string            app_name;
  std::string            log_filename;
  ocudulog::basic_levels log_level        = ocudulog::basic_levels::info;
  bool                   flush_app_banner = false;
};

/// \brief Application console, command dispatcher and message banners.
///
/// The broker, executor and logger outlive the service. Construction, destruction and session
/// management run outside the console executor, while that executor is running.
class cmdline
{
public:
  /// Running console session.
  class session
  {
  public:
    session(const session&)            = delete;
    session& operator=(const session&) = delete;

    /// Stops console input and announces application shutdown.
    ~session();

  private:
    friend class cmdline;
    explicit session(cmdline& owner_) : owner(owner_) {}

    cmdline& owner;
  };

  cmdline(cmdline_config cfg, io_broker& broker, task_executor& executor, ocudulog::basic_logger& logger);
  ~cmdline();

  /// Announces the application name and build version.
  static void announce_app_and_version(std::string_view app_name);

  /// Logs the application build parameters.
  static void log_build_info(ocudulog::basic_logger& logger);

  /// Registers commands before the session starts, taking ownership of them.
  void add_commands(span<std::unique_ptr<cmdline_command>> commands);

  /// Returns the writer for console output.
  console_writer& get_writer();

  /// Announces application startup and enables input until the returned session ends.
  ///
  /// Call from outside the console executor, with the executor running. The service outlives the session.
  [[nodiscard]] session start();

private:
  class impl;
  std::unique_ptr<impl> implementation;
};

} // namespace app_services
} // namespace ocudu
