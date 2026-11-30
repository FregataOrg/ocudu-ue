// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "os_sched_affinity_manager.h"
#include "ocudu/support/executors/task_execution_manager.h"
#include <chrono>
#include <optional>
#include <vector>

namespace ocudu {

class timer_manager;
class executor_metrics_channel_registry;

/// \brief Configuration of the application main worker pool.
///
/// Comes from the application expert execution configuration (main_pool section of the app configuration).
struct worker_manager_main_pool_config {
  /// Size, in number of threads, of the main thread pool. If not set, it is derived from the units requests.
  std::optional<unsigned> nof_threads;
  /// Main thread pool task queue size.
  unsigned task_queue_size;
  /// Main thread pool back-off period, in microseconds, when the task queue is empty.
  std::chrono::microseconds backoff_period{50};
  /// Main thread pool CPU affinity configuration.
  os_sched_affinity_config affinity_cfg;
};

/// \brief Execution resources required by the application.
///
/// Filled through application_unit::fill_worker_manager_config(). It does not identify who required what: the worker
/// manager builds the worker topology from these requirements without knowing which units or layers exist.
struct worker_requirements {
  /// \brief Number of main pool workers expected to be kept busy.
  ///
  /// Only used to derive the main pool size when worker_manager_main_pool_config::nof_threads is not set. E.g. DU low
  /// adds one per antenna and DU high one per cell.
  unsigned nof_main_pool_workers_hint = 0;
  /// \brief Requirements of the dedicated workers (threads outside the main pool).
  ///
  /// The worker manager creates and owns all the dedicated workers. Once created, their executors are retrieved by
  /// queue name.
  std::vector<execution_config_helper::single_worker> dedicated_worker_requirements;
};

/// \brief Worker manager configuration.
///
/// Layer agnostic: it does not reference any application unit nor any layer. The executor mappers of each layer
/// (CU-CP, CU-UP, DU high, DU low, RU, PCAPs) are built by their unit on top of the executors provided by the worker
/// manager.
struct worker_manager_config {
  /// Main thread pool configuration.
  worker_manager_main_pool_config main_pool;
  /// Execution resources required by the application.
  worker_requirements requirements;
  /// Application timers.
  timer_manager* app_timers = nullptr;
  /// Executor metrics channel registry.
  executor_metrics_channel_registry* exec_metrics_channel_registry = nullptr;
};

} // namespace ocudu
