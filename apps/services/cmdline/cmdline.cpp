// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cmdline.h"
#include "apps/services/application_message_banners.h"
#include "cmdline_input.h"
#include "console_terminal.h"
#include "ocudu/support/executors/sync_task_executor.h"
#include <thread>

using namespace ocudu;
using namespace app_services;

class cmdline::impl
{
public:
  impl(cmdline_config cfg_, io_broker& broker, task_executor& executor_, ocudulog::basic_logger& logger_) :
    cfg(std::move(cfg_)), executor(executor_), logger(logger_), terminal(broker, executor, logger, cfg.log_filename)
  {
  }

  ~impl()
  {
    on_console([this]() {
      stop_on_console();
      input.reset();
    });
  }

  void add_commands(span<std::unique_ptr<cmdline_command>> new_commands)
  {
    ocudu_assert(!input, "Commands must be registered before starting the console");
    for (auto& command : new_commands) {
      commands.push_back(std::move(command));
    }
  }

  void start()
  {
    on_console([this]() {
      ocudu_assert(!input, "The console session can only start once");
      // Input and the prompt share the banner's executor, so neither can appear before it.
      banner = std::make_unique<application_message_banners>(cfg.app_name,
                                                             cfg.log_filename == "stdout" ? std::string_view()
                                                                                          : cfg.log_filename,
                                                             logger,
                                                             cfg.log_level,
                                                             cfg.flush_app_banner);
      input  = std::make_unique<cmdline_input>(terminal, commands, fmt::format("{}> ", cfg.app_name));
      terminal.refresh();
    });
  }

  void stop()
  {
    on_console([this]() { stop_on_console(); });
  }

  console_writer& get_writer() { return terminal; }

private:
  void stop_on_console()
  {
    if (!banner) {
      return;
    }
    input->stop();
    terminal.set_live_block({});
    banner.reset();
  }

  template <typename Task>
  void on_console(Task task)
  {
    sync_execute(executor, task, [this]() {
      logger.warning("Postponing console lifecycle operation: console task queue is full");
      std::this_thread::sleep_for(std::chrono::milliseconds{1});
    });
  }

  cmdline_config                                cfg;
  task_executor&                                executor;
  ocudulog::basic_logger&                       logger;
  console_terminal                              terminal;
  std::vector<std::unique_ptr<cmdline_command>> commands;
  std::unique_ptr<cmdline_input>                input;
  std::unique_ptr<application_message_banners>  banner;
};

cmdline::cmdline(cmdline_config cfg, io_broker& broker, task_executor& executor, ocudulog::basic_logger& logger) :
  implementation(std::make_unique<impl>(std::move(cfg), broker, executor, logger))
{
}

cmdline::~cmdline() = default;

void cmdline::announce_app_and_version(std::string_view app_name)
{
  application_message_banners::announce_app_and_version(app_name);
}

void cmdline::log_build_info(ocudulog::basic_logger& logger)
{
  application_message_banners::log_build_info(logger);
}

void cmdline::add_commands(span<std::unique_ptr<cmdline_command>> commands)
{
  implementation->add_commands(commands);
}

console_writer& cmdline::get_writer()
{
  return implementation->get_writer();
}

cmdline::session cmdline::start()
{
  implementation->start();
  return session(*this);
}

cmdline::session::~session()
{
  owner.implementation->stop();
}
