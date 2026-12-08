// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/support/executors/strand_executor.h"
#include "ocudu/support/executors/task_worker.h"
#include "ocudu/ue/stack/ue_executor_mapper.h"
#include <array>

namespace ocudu::oue {

/// UE executor mapping with a dedicated worker for the UE strand.
class ue_thread_executor_mapper final : public ue_executor_mapper
{
  static constexpr unsigned   queue_size = 1024;
  static constexpr std::array lane_queues{concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size},
                                          concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size},
                                          concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size}};

public:
  ~ue_thread_executor_mapper() override { stop(); }

  task_executor& rt_executor() override { return rt; }
  task_executor& ctrl_executor() override { return ue_strand.get_executors()[0]; }
  task_executor& ul_data_executor() override { return ue_strand.get_executors()[1]; }
  task_executor& dl_data_executor() override { return ue_strand.get_executors()[2]; }
  task_executor& crypto_executor() override { return crypto; }
  task_executor& io_executor() override { return io; }
  task_executor& rlc_cleanup_executor() override { return ctrl_executor(); }

  /// Joins all workers after the test completes its cross-executor work.
  void stop()
  {
    io_worker.stop();
    crypto_worker.stop();
    rt_worker.stop();
    ue_worker.stop();
  }

private:
  task_worker                          rt_worker{"ue_rt_test", queue_size};
  task_worker                          ue_worker{"ue_strand_test", queue_size};
  task_worker                          crypto_worker{"ue_crypto_test", queue_size};
  task_worker                          io_worker{"ue_io_test", queue_size};
  task_worker_executor                 rt{rt_worker};
  task_worker_executor                 ue{ue_worker};
  task_worker_executor                 crypto{crypto_worker};
  task_worker_executor                 io{io_worker};
  priority_task_strand<task_executor*> ue_strand{&ue, lane_queues};
};

} // namespace ocudu::oue
