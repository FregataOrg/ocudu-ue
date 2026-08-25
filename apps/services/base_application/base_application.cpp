// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "base_application.h"
#include "apps/helpers/metrics/metrics_helpers.h"
#include "apps/services/application_message_banners.h"
#include "ocudu/support/backtrace.h"
#include "ocudu/support/signal_handling.h"
#include "ocudu/support/versioning/version.h"

using namespace ocudu;
using namespace app_services;

std::atomic<bool> base_application::is_app_running = {true};
base_application* base_application::instance       = nullptr;

/// Maximum number of configuration files allowed to be concatenated in the command line.
static constexpr unsigned MAX_CONFIG_FILES = 10;

base_application::base_application(std::string_view app_name_, std::string cli_description_) : app_name(app_name_)
{
  ocudu_assert(instance == nullptr, "Only one base_application instance is allowed per process");
  instance = this;

  set_error_handler(&base_application::app_error_report_handler);

  application_message_banners::announce_app_and_version(app_name);

  register_interrupt_signal_handler(&base_application::interrupt_signal_handler);
  register_cleanup_signal_handler(&base_application::cleanup_signal_handler);

  enable_backtrace();

  app_cli = std::make_unique<CLI::App>(std::move(cli_description_));
}

base_application::~base_application()
{
  register_interrupt_signal_handler(nullptr);
  register_cleanup_signal_handler(nullptr);
  set_error_handler(nullptr);
}

void base_application::configure_cli11_generic_args()
{
  fmt::memory_buffer buffer;
  format_to(std::back_inserter(buffer), "{} version {} ({})", app_name, get_version(), get_build_hash());
  app_cli->set_version_flag("-v,--version", ocudu::to_c_str(buffer));
  app_cli->set_config("-c,", config_file, "Read config from file", false)->expected(1, MAX_CONFIG_FILES);
}

int base_application::parse_args(int argc, char** argv)
{
  try {
    app_cli->parse(argc, argv);
  } catch (const CLI::ParseError& e) {
    return app_cli->exit(e);
  }

  return 0U;
}

void base_application::create_log_sink(const std::string& filename) const
{
  ocudulog::sink* log_sink =
      (filename == "stdout") ? ocudulog::create_stdout_sink() : ocudulog::create_file_sink(filename);
  if (log_sink == nullptr) {
    report_error("Could not create application main log sink.\n");
  }
  ocudulog::set_default_sink(*log_sink);
  ocudulog::init();
}

void base_application::register_common_app_logs(const logger_appconfig&            log_cfg,
                                                std::string_view                   app_logger_name,
                                                span<const std::string>            lib_channel_ids,
                                                const app_helpers::metrics_config& metrics_cfg) const
{
  // Set log-level of app and all non-layer specific components to app level.
  for (const auto& id : lib_channel_ids) {
    auto& logger = ocudulog::fetch_basic_logger(id, false);
    logger.set_level(log_cfg.lib_level);
    logger.set_hex_dump_max_size(log_cfg.hex_max_size);
  }

  auto& app_logger = ocudulog::fetch_basic_logger(std::string(app_logger_name), false);
  app_logger.set_level(ocudulog::basic_levels::info);
  application_message_banners::log_build_info(app_logger);
  app_logger.set_level(log_cfg.all_level);
  app_logger.set_hex_dump_max_size(log_cfg.hex_max_size);

  {
    auto& generic_app_logger = ocudulog::fetch_basic_logger("APP", false);
    generic_app_logger.set_level(log_cfg.all_level);
    generic_app_logger.set_hex_dump_max_size(log_cfg.hex_max_size);
  }

  auto& config_logger = ocudulog::fetch_basic_logger("CONFIG", false);
  config_logger.set_level(log_cfg.config_level);
  config_logger.set_hex_dump_max_size(log_cfg.hex_max_size);

  app_helpers::initialize_metrics_log_channels(metrics_cfg, log_cfg.hex_max_size);
}

void base_application::run_until_stopped(std::string_view        log_filename,
                                         ocudulog::basic_logger& logger,
                                         ocudulog::basic_levels  all_level,
                                         bool                    flush_app_banner)
{
  application_message_banners app_banner(
      app_name, log_filename == "stdout" ? std::string_view() : log_filename, logger, all_level, flush_app_banner);

  while (is_app_running) {
    std::this_thread::sleep_for(std::chrono::milliseconds(250U));
  }
}

void base_application::interrupt_signal_handler(int)
{
  is_app_running = false;
}

void base_application::cleanup_signal_handler(int signal)
{
  if (instance != nullptr) {
    instance->cleanup_sig_dispatcher.notify_signal(signal);
  }

  ocudulog::fetch_basic_logger("APP").error("Emergency flush of the logger");
  ocudulog::flush();
}

void base_application::app_error_report_handler()
{
  ocudulog::fetch_basic_logger("APP").error("Emergency flush of the logger");
  ocudulog::flush();
}
