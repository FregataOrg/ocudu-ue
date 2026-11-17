// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ru_sdr_config_cli11_schema.h"
#include "apps/helpers/logger/logger_appconfig_cli11_utils.h"
#include "apps/helpers/metrics/metrics_config_cli11_schema.h"
#include "apps/services/worker_manager/cli11_cpu_affinities_parser_helper.h"
#include "ru_sdr_config.h"
#include "ocudu/ru/sdr/ru_sdr_lower_phy_factory.h"
#include "ocudu/support/cli11_utils.h"
#include "ocudu/support/config_parsers.h"

using namespace ocudu;

static void configure_cli11_amplitude_control_args(CLI::App& app, amplitude_control_unit_config& amplitude_params)
{
  add_option(app,
             "--tx_gain_backoff",
             amplitude_params.gain_backoff_dB,
             "Gain back-off to accommodate the signal PAPR in decibels")
      ->capture_default_str();
}

static void configure_cli11_ru_sdr_expert_args(CLI::App& app, ru_sdr_unit_expert_config& config)
{
  auto tx_mode_check = [](const std::string& value) -> std::string {
    if (value == "continuous" || value == "discontinuous" || value == "same-port") {
      return {};
    }
    return "Invalid transmission mode. Accepted values [continuous,discontinuous,same-port]";
  };

  add_option(app,
             "--low_phy_dl_throttling",
             config.lphy_dl_throttling,
             "System time-based throttling.\n"
             "Determines a minimum baseband processor period time between downlink packets. It is expressed as a \n"
             "fraction of the time equivalent to the number of samples in the baseband buffer. Set to 0.9 to ensure \n"
             "that the downlink packets are processed with a minimum period of 90% of the buffer duration.\n"
             "Set to zero to disable this feature.")
      ->capture_default_str();
  add_option(app,
             "--low_phy_dl_out_of_order_tx",
             config.lphy_dl_out_of_order_tx,
             "Downlink out-of-order transmission.\n"
             "Transmits each downlink slot as soon as its baseband is ready, regardless of the slot order. It \n"
             "requires a radio that accepts transmissions with non-increasing timestamps. The OCUDU software lower \n"
             "PHY does not support it.")
      ->capture_default_str();
  add_option(app,
             "--tx_mode",
             config.transmission_mode,
             "Selects a radio transmission mode. Discontinuous modes are not supported by all radios.\n"
             "  continuous:    the TX chain is always active.\n"
             "  discontinuous: the transmitter stops when there is no data to transmit.\n"
             "  same-port:     the radio transmits and receives from the same antenna port.\n")
      ->capture_default_str()
      ->check(tx_mode_check);

  add_option(app,
             "--power_ramping_time_us",
             config.power_ramping_time_us,
             "Specifies the power ramping time in microseconds, it proactively initiates the transmission and \n"
             "mitigates transient effects.")
      ->capture_default_str();
}

static void configure_cli11_ru_sdr_args(CLI::App& app, ru_sdr_unit_config& config)
{
  static const char* time_format = "%Y-%m-%d %H:%M:%S";

  add_option(app, "--srate", config.srate_MHz, "Sample rate in MHz")->capture_default_str();
  add_option(app, "--device_driver", config.device_driver, "Device driver name")->capture_default_str();
  add_option(app, "--device_args", config.device_arguments, "Optional device arguments")->capture_default_str();
  add_option(app, "--tx_gain", config.tx_gain_dB, "Transmit gain in decibels")->capture_default_str();
  add_option(app, "--rx_gain", config.rx_gain_dB, "Receive gain in decibels")->capture_default_str();
  add_option(app, "--freq_offset", config.center_freq_offset_Hz, "Center frequency offset in hertz")
      ->capture_default_str();
  add_option(app, "--clock_ppm", config.calibrate_clock_ppm, "Clock calibration in PPM.")->capture_default_str();
  add_option(app, "--lo_offset", config.lo_offset_MHz, "LO frequency offset in MHz")->capture_default_str();
  add_option(app, "--clock", config.clock_source, "Clock source")->capture_default_str();
  add_option(app, "--sync", config.synch_source, "Time synchronization source")->capture_default_str();
  add_option(app, "--otw_format", config.otw_format, "Over-the-wire format")->capture_default_str();
  add_option_function<std::string>(
      app,
      "--time_alignment_calibration",
      [&config](const std::string& value) {
        if (!value.empty() && value != "auto") {
          std::stringstream ss(value);
          int               ta_samples;
          ss >> ta_samples;
          config.time_alignment_calibration = ta_samples;
        }
      },
      "Rx to Tx radio time alignment calibration in samples.\n"
      "Positive values reduce the RF transmission delay with respect\n"
      "to the RF reception, while negative values increase it")
      ->check([](const std::string& value) -> std::string {
        // Check for valid option "auto".
        if (value == "auto") {
          return "";
        }

        // Check for a valid integer number;
        CLI::TypeValidator<int> IntegerValidator("INTEGER");
        return IntegerValidator(value);
      })
      ->default_str("auto");
  add_option_function<std::string>(
      app,
      "--start_time",
      [&config](std::string value) {
        //
        if (value.empty()) {
          config.start_time = std::nullopt;
          return;
        }

        //
        std::tm            tm;
        std::istringstream ss(value);
        ss >> std::get_time(&tm, time_format);

        if (ss.fail()) {
          config.start_time = std::nullopt;
          return;
        }

        config.start_time.emplace(std::chrono::system_clock::from_time_t(std::mktime(&tm)));
      },
      "Optional radio start time.\n"
      "The time must be with format %Y-%m-%d %H:%M:%S.")
      ->check([](std::string value) -> std::string {
        // Try parsing the time.
        std::tm            tm;
        std::istringstream ss(value);
        ss >> std::get_time(&tm, time_format);

        if (ss.fail()) {
          return fmt::format(
              "The starting time '{}' format does not match the expected format: '{}'.\n", value, time_format);
        }

        // Success.
        return {};
      })
      ->default_str("auto");

  add_option(app,
             "--dl_freq_Hz",
             config.dl_freq_override_Hz,
             "Downlink frequency in Hz. If present, it overrides the one derived by DL ARFCN and NR Band.")
      ->capture_default_str();

  add_option(app,
             "--ul_freq_Hz",
             config.ul_freq_override_Hz,
             "Uplink frequency in Hz. If present, it overrides the one derived by UL ARFCN and NR Band.")
      ->capture_default_str();

  // Amplitude control configuration.
  CLI::App* amplitude_control_subcmd = add_subcommand(app, "amplitude_control", "Amplitude control parameters");
  configure_cli11_amplitude_control_args(*amplitude_control_subcmd, config.amplitude_cfg);

  // Expert configuration.
  CLI::App* expert_subcmd = add_subcommand(app, "expert_cfg", "Generic Radio Unit expert configuration");
  configure_cli11_ru_sdr_expert_args(*expert_subcmd, config.expert_cfg);
}

static void configure_cli11_log_args(CLI::App& app, ru_sdr_unit_logger_config& log_params)
{
  app_helpers::add_log_option(app, log_params.radio_level, "--radio_level", "Radio log level");
  app_helpers::add_log_option(app, log_params.phy_level, "--phy_level", "PHY log level");
}

static void configure_cli11_cell_affinity_args(CLI::App& app, ru_sdr_unit_cpu_affinities_cell_config& config)
{
  add_option_function<std::string>(
      app,
      "--ru_cpus",
      [&config](const std::string& value) { parse_affinity_mask(config.ru_cpu_cfg.mask, value, "ru_cpus"); },
      "Number of CPUs used for the Radio Unit tasks");

  add_option_function<std::string>(
      app,
      "--ru_pinning",
      [&config](const std::string& value) {
        config.ru_cpu_cfg.pinning_policy = to_affinity_mask_policy(value);
        if (config.ru_cpu_cfg.pinning_policy == sched_affinity_mask_policy::last) {
          report_error("Incorrect value={} used in {} property", value, "ru_pinning");
        }
      },
      "Policy used for assigning CPU cores to the Radio Unit tasks");

  add_option_function<std::string>(
      app,
      "--pool_cpus",
      [&config](const std::string& value) {
        os_sched_affinity_bitmask mask;
        parse_affinity_mask(mask, value, "pool_cpus");
        config.pool_cpus = mask;
      },
      "CPUs used for the lower PHY dedicated thread pool. Only used by the dedicated_pool execution profile. Defaults "
      "to the Radio Unit CPUs");

  add_option_function<std::string>(
      app,
      "--pool_pinning",
      [&config](const std::string& value) {
        sched_affinity_mask_policy policy = to_affinity_mask_policy(value);
        if (policy == sched_affinity_mask_policy::last) {
          report_error("Incorrect value={} used in {} property", value, "pool_pinning");
        }
        config.pool_pinning = policy;
      },
      "Policy used for assigning CPU cores to the lower PHY dedicated thread pool. Only used by the dedicated_pool "
      "execution profile. Defaults to the Radio Unit pinning policy");
}

static void configure_cli11_lower_phy_dedicated_pool_args(CLI::App&                                    app,
                                                          ru_sdr_unit_lower_phy_dedicated_pool_config& config)
{
  add_option(app, "--nof_threads", config.nof_threads, "Number of threads of the thread pool of each cell")
      ->capture_default_str()
      ->check(CLI::Range(1U, 64U));
  add_option(app,
             "--backoff_period",
             config.backoff_period,
             "Thread back-off period in microseconds, when the task queue is empty")
      ->capture_default_str();
  add_option(app, "--priority", config.priority, "Absolute real-time priority of the thread pool threads")
      ->capture_default_str()
      ->check(CLI::Range(os_thread_realtime_priority::min().native(), os_thread_realtime_priority::max().native()));

  CLI::App* mapped_subcmd =
      add_subcommand(app,
                     "pool_mapped_executors",
                     "Lower PHY executors that run in the thread pool. Executors that are not mapped to the thread "
                     "pool run in the same worker as in the triple execution profile")
          ->configurable();
  auto& mapped = config.pool_mapped_executors;
  add_option(*mapped_subcmd, "--tx", mapped.tx, "Baseband transmission. Otherwise, it runs in a transmit worker")
      ->capture_default_str();
  add_option(*mapped_subcmd, "--rx", mapped.rx, "Baseband reception. Otherwise, it runs in a receive worker")
      ->capture_default_str();
  add_option(*mapped_subcmd,
             "--ul_alignment",
             mapped.ul_alignment,
             "Uplink baseband alignment. Otherwise, it runs in an uplink worker")
      ->capture_default_str();
  add_option(*mapped_subcmd,
             "--dl_modulation",
             mapped.dl_modulation,
             "Downlink OFDM modulation. Otherwise, it runs in the main thread pool")
      ->capture_default_str();
  add_option(*mapped_subcmd,
             "--ul_demodulation",
             mapped.ul_demodulation,
             "Uplink OFDM demodulation. Otherwise, it runs in the main thread pool")
      ->capture_default_str();
  add_option(*mapped_subcmd, "--prach", mapped.prach, "PRACH demodulation. Otherwise, it runs in the main thread pool")
      ->capture_default_str();
}

static void configure_cli11_lower_phy_threads_args(CLI::App& app, ru_sdr_unit_expert_threads_config& config)
{
  lower_phy_thread_profile& execution_profile = config.execution_profile;

  add_option_function<std::string>(
      app,
      "--execution_profile",
      [&execution_profile](const std::string& value) {
        if (value == "single") {
          execution_profile = lower_phy_thread_profile::single;
        } else if (value == "dual") {
          execution_profile = lower_phy_thread_profile::dual;
        } else if (value == "triple") {
          execution_profile = lower_phy_thread_profile::triple;
        } else if (value == "dedicated_pool") {
          execution_profile = lower_phy_thread_profile::dedicated_pool;
        }
      },
      "Lower physical layer executor profile [single, dual, triple, dedicated_pool].\n"
      " - single: one task worker for all the lower physical layer task executors.\n"
      " - dual: two task workers - one for the downlink and one for the uplink.\n"
      " - triple: dedicated task workers for each of the subtasks (demodulation, reception and transmission).\n"
      " - dedicated_pool: a thread pool per cell. The dedicated_pool section selects the executors that run in it.")
      ->check([](const std::string& value) -> std::string {
        if ((value == "single") || (value == "dual") || (value == "triple") || (value == "dedicated_pool")) {
          return "";
        }

        return "Invalid executor profile. Valid profiles are: single, dual, triple and dedicated_pool.";
      })
      ->default_function([&execution_profile]() -> std::string {
        switch (execution_profile) {
          case lower_phy_thread_profile::blocking:
            return "blocking";
          case lower_phy_thread_profile::single:
            return "single";
          case lower_phy_thread_profile::dual:
            return "dual";
          case lower_phy_thread_profile::triple:
            return "triple";
          case lower_phy_thread_profile::dedicated_pool:
            return "dedicated_pool";
          default:
            break;
        }
        return {};
      })
      ->capture_default_str();

  CLI::App* dedicated_pool_subcmd =
      add_subcommand(app, "dedicated_pool", "Lower PHY dedicated thread pool configuration")->configurable();
  configure_cli11_lower_phy_dedicated_pool_args(*dedicated_pool_subcmd, config.dedicated_pool);
}

static void configure_cli11_expert_execution_args(CLI::App& app, ru_sdr_unit_expert_execution_config& config)
{
  // Threads section.
  CLI::App* threads_subcmd = add_subcommand(app, "threads", "Threads configuration")->configurable();

  // Lower PHY threads.
  CLI::App* lower_phy_threads_subcmd =
      add_subcommand(*threads_subcmd, "lower_phy", "Lower PHY thread configuration")->configurable();
  configure_cli11_lower_phy_threads_args(*lower_phy_threads_subcmd, config.threads);

  // Cell affinity section.
  // The Radio Unit types share the cell affinities list and each one defines its own keys.
  add_option_object_list<ru_sdr_unit_cpu_affinities_cell_config>(
      app,
      "--cell_affinities",
      config.cell_affinities,
      configure_cli11_cell_affinity_args,
      "Sets the cell CPU affinities configuration on a per cell basis",
      nullptr,
      object_list_extras::tolerate_unknown);
}

static void configure_cli11_metrics_args(CLI::App& app, ru_sdr_unit_metrics_config& config)
{
  CLI::App* layers_subcmd = add_subcommand(app, "layers", "Layer basis metrics configuration")->configurable();
  add_option(*layers_subcmd, "--enable_ru", config.enable_ru_metrics, "Enable Radio Unit metrics");
}

static void configure_cli11_trace_args(CLI::App& app, ru_sdr_unit_tracer_config& config)
{
  CLI::App* layers_subcmd = add_subcommand(app, "layers", "Layer basis tracing configuration")->configurable();
  add_option(*layers_subcmd, "--ru_enable", config.executor_tracing_enable, "Enable tracing for RU executors")
      ->capture_default_str();
}

void ocudu::configure_cli11_with_ru_sdr_config_schema(CLI::App& app, ocudu::ru_sdr_unit_config& parsed_cfg)
{
  /// RU SDR section.
  CLI::App* ru_sdr_subcmd = add_subcommand(app, "ru_sdr", "SDR Radio Unit configuration")->configurable();
  configure_cli11_ru_sdr_args(*ru_sdr_subcmd, parsed_cfg);

  // Loggers section.
  CLI::App* log_subcmd = add_subcommand(app, "log", "Logging configuration")->configurable();
  configure_cli11_log_args(*log_subcmd, parsed_cfg.loggers);

  // Expert execution section.
  CLI::App* expert_subcmd = add_subcommand(app, "expert_execution", "Expert execution configuration")->configurable();
  configure_cli11_expert_execution_args(*expert_subcmd, parsed_cfg.expert_execution_cfg);

  // Metrics section.
  app_helpers::configure_cli11_with_metrics_appconfig_schema(app, parsed_cfg.metrics_cfg.metrics_cfg);
  CLI::App* metrics_subcmd = add_subcommand(app, "metrics", "Metrics configuration")->configurable();
  configure_cli11_metrics_args(*metrics_subcmd, parsed_cfg.metrics_cfg);

  // Tracer section.
  CLI::App* trace_subcmd = add_subcommand(app, "trace", "General tracer configuration")->configurable();
  configure_cli11_trace_args(*trace_subcmd, parsed_cfg.tracer);

  // Sections of the selected lower PHY library.
  register_ru_sdr_lower_phy_cli11_schema(app, parsed_cfg);
}

void ocudu::autoderive_ru_sdr_parameters_after_parsing(CLI::App&           app,
                                                       ru_sdr_unit_config& parsed_cfg,
                                                       unsigned            nof_cells)
{
  if (parsed_cfg.expert_execution_cfg.cell_affinities.size() < nof_cells) {
    parsed_cfg.expert_execution_cfg.cell_affinities.resize(nof_cells);
  }

  // Set the lower PHY to blocking for ZMQ.
  if (parsed_cfg.device_driver == "zmq") {
    parsed_cfg.expert_execution_cfg.threads.execution_profile = lower_phy_thread_profile::blocking;
  }

  // Both are network-based transports carrying digital samples.
  if (parsed_cfg.device_driver == "zmq" || parsed_cfg.device_driver == "difi") {
    // Default TX/RX gains to 0 dB for ZMQ if not explicitly configured. The non-zero defaults are tuned for USRP
    // hardware and cause clipping with ZMQ.
    CLI::App* ru_sdr_subcmd = app.get_subcommand("ru_sdr");
    if (ru_sdr_subcmd->get_option("--tx_gain")->count() == 0) {
      parsed_cfg.tx_gain_dB = 0.0;
    }
    if (ru_sdr_subcmd->get_option("--rx_gain")->count() == 0) {
      parsed_cfg.rx_gain_dB = 0.0;
    }
  }
}
