// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/executors/strand_executor.h"
#include "ocudu/ue/stack/ue_executor_mapper.h"
#include <array>

namespace ocudu::oue {

/// \brief Manual UE executor mapping backed by the deterministic fixture's workers.
///
/// Register the crypto and I/O workers with add_worker() and call stop_workers() before destroying the mapper.
class ue_manual_executor_mapper final : public ue_executor_mapper
{
  static constexpr unsigned   queue_size = 1024;
  static constexpr std::array lane_queues{concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size},
                                          concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size},
                                          concurrent_queue_params{concurrent_queue_policy::lockfree_mpmc, queue_size}};

public:
  ue_manual_executor_mapper(manual_task_worker& rt_worker, manual_task_worker& ctrl_worker) :
    rt(rt_worker), ue_strand(&ctrl_worker, lane_queues)
  {
  }

  task_executor&      rt_executor() override { return rt; }
  task_executor&      ctrl_executor() override { return ue_strand.get_executors()[0]; }
  task_executor&      ul_data_executor() override { return ue_strand.get_executors()[1]; }
  task_executor&      dl_data_executor() override { return ue_strand.get_executors()[2]; }
  manual_task_worker& crypto_executor() override { return crypto; }
  manual_task_worker& io_executor() override { return io; }
  task_executor&      rlc_cleanup_executor() override { return ctrl_executor(); }

private:
  manual_task_worker&                  rt;
  priority_task_strand<task_executor*> ue_strand;
  manual_task_worker                   crypto{queue_size, false, true};
  manual_task_worker                   io{queue_size, false, true};
};

} // namespace ocudu::oue
