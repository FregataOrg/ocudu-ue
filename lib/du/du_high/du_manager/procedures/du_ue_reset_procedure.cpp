// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "du_ue_reset_procedure.h"
#include "../du_ue/du_ue_manager.h"
#include "await_all_ues.h"
#include "ue_deletion_procedure.h"
#include "ocudu/support/async/async_timer.h"
#include <algorithm>

using namespace ocudu;
using namespace odu;

du_ue_reset_procedure::du_ue_reset_procedure(const std::vector<du_ue_index_t>&                  ues_to_reset_,
                                             du_ue_manager&                                     ue_mng_,
                                             const du_manager_params&                           du_params_,
                                             const std::optional<f1_reset_request::cause_type>& cause_) :
  ues_to_reset(ues_to_reset_),
  ue_mng(ue_mng_),
  du_params(du_params_),
  cause(cause_),
  timer(du_params.services.timers.create_unique_timer(du_params.services.du_mng_exec))
{
}

void du_ue_reset_procedure::operator()(coro_context<async_task<void>>& ctx)
{
  CORO_BEGIN(ctx);

  // Launch tasks to remove UEs in their respective schedulers.
  CORO_AWAIT(reset_ues());

  if (cause.has_value()) {
    // Trigger F1 Reset towards CU.
    CORO_AWAIT(du_params.f1ap.conn_mng.handle_f1_reset_request(f1_reset_request{ues_to_reset, cause.value()}));
  }

  CORO_RETURN();
}

async_task<void> du_ue_reset_procedure::reset_ues()
{
  if (ues_to_reset.empty()) {
    // Need to delete all UEs. Update ues_to_reset with current UEs.
    auto& ue_db = ue_mng.get_du_ues();
    ues_to_reset.reserve(ue_db.size());
    for (const auto& u : ue_db) {
      ues_to_reset.push_back(u.ue_index);
    }
  }

  // Partition UEs into those that still need a fresh deletion and those whose removal was already
  // initiated by another procedure (e.g. an independent F1AP UE Context Release Command). The latter must
  // not be re-targeted with a second, concurrent ue_deletion_procedure; instead, we poll until that
  // removal actually completes.
  std::vector<du_ue_index_t> to_delete;
  std::vector<du_ue_index_t> to_poll;
  for (du_ue_index_t ue_index : ues_to_reset) {
    du_ue* u = ue_mng.find_ue(ue_index);
    if (u == nullptr) {
      continue;
    }
    if (u->being_removed) {
      to_poll.push_back(ue_index);
    } else {
      to_delete.push_back(ue_index);
    }
  }

  return launch_async([this, to_delete = std::move(to_delete), to_poll = std::move(to_poll)](
                          coro_context<async_task<void>>& ctx) mutable {
    CORO_BEGIN(ctx);

    // Remove UEs from within their own task scheduler.
    // Note: This is needed to ensure sequential handling of the UE procedures and state.
    CORO_AWAIT(delete_ues(std::move(to_delete)));

    // Wait for UEs already being removed by another procedure to actually finish.
    CORO_AWAIT(poll_pending_removals(std::move(to_poll)));

    CORO_RETURN();
  });
}

async_task<void> du_ue_reset_procedure::delete_ues(std::vector<du_ue_index_t> ues)
{
  return await_all_ues(
      ue_mng, ues, [this](du_ue& u) { return launch_async<ue_deletion_procedure>(u.ue_index, ue_mng, du_params); });
}

async_task<void> du_ue_reset_procedure::poll_pending_removals(std::vector<du_ue_index_t> ue_indexes)
{
  return launch_async([this, ue_indexes = std::move(ue_indexes)](coro_context<async_task<void>>& ctx) mutable {
    CORO_BEGIN(ctx);

    while (true) {
      ue_indexes.erase(std::remove_if(ue_indexes.begin(),
                                      ue_indexes.end(),
                                      [this](du_ue_index_t idx) { return ue_mng.find_ue(idx) == nullptr; }),
                       ue_indexes.end());
      if (ue_indexes.empty()) {
        break;
      }
      CORO_AWAIT(async_wait_for(timer, pending_removal_poll_period));
    }

    CORO_RETURN();
  });
}
