// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "du_ue_controller_impl.h"
#include "ocudu/du/du_high/du_manager/du_manager_params.h"
#include "ocudu/mac/mac_ue_configurator.h"
#include "ocudu/support/async/async_no_op_task.h"
#include "ocudu/support/async/execute_on_blocking.h"
#include "ocudu/support/async/manual_event.h"

using namespace ocudu;
using namespace odu;

/// Guard timeout for the SRB RLC TX buffer flush performed before disconnecting the bearers. It bounds the teardown
/// latency in case the buffer never drains (e.g. the UE is no longer scheduled). The flush normally completes much
/// earlier, as soon as the pending STATUS PDU is handed to the lower layers, but 20ms is defined for heavy UE amount
/// scenario.
static constexpr std::chrono::milliseconds srb_tx_flush_timeout{20};

static const char* get_rlf_cause_str(rlf_cause cause)
{
  switch (cause) {
    case rlf_cause::max_mac_kos_reached:
      return "MAC max KOs reached";
    case rlf_cause::max_rlc_retxs_reached:
      return "RLC max ReTxs reached";
    case rlf_cause::rlc_protocol_failure:
      return "RLC protocol failure";
    default:
      break;
  }
  return "unknown";
}

namespace {

/// Adapter between MAC and DU manager RLF detection handler.
class mac_rlf_du_adapter final : public mac_ue_radio_link_notifier
{
public:
  mac_rlf_du_adapter(du_ue_index_t ue_index_, du_ue_manager_repository& ue_db_) : ue_index(ue_index_), ue_db(ue_db_) {}

  void on_rlf_detected() override
  {
    // Note: The UE might have already been deleted by the time this method is called, so we need to check if it still
    // exists.
    du_ue* u = ue_db.find_ue(ue_index);
    if (u == nullptr) {
      return;
    }
    u->handle_rlf_detection(rlf_cause::max_mac_kos_reached);
  }

  void on_crnti_ce_received() override
  {
    du_ue* u = ue_db.find_ue(ue_index);
    if (u == nullptr) {
      return;
    }
    u->handle_crnti_ce_detection();
  }

private:
  du_ue_index_t             ue_index;
  du_ue_manager_repository& ue_db;
};

/// Adapter between RLC and DU manager RLF detection handler.
class rlc_rlf_du_adapter : public rlc_tx_upper_layer_control_notifier
{
public:
  rlc_rlf_du_adapter(du_ue_index_t ue_index_, du_ue_manager_repository& ue_db_, task_executor& ctrl_exec_) :
    ue_index(ue_index_), ue_db(ue_db_), ctrl_exec(ctrl_exec_)
  {
  }

  void on_protocol_failure() override { dispatch_impl(rlf_cause::rlc_protocol_failure); }
  void on_max_retx() override { dispatch_impl(rlf_cause::max_rlc_retxs_reached); }

private:
  void dispatch_impl(rlf_cause cause)
  {
    bool prev_value = rlf_triggered.exchange(true, std::memory_order_relaxed);
    if (prev_value) {
      // RLF already dispatched. Do not bother to dispatch an RLF due RLC failure again.
      return;
    }
    // Dispatch RLF handling to DU manager execution context.
    bool dispatched = ctrl_exec.execute([ue_idx = ue_index, ue_db_ptr = &ue_db, cause]() {
      // Note: The UE might have already been deleted by the time this method is called, so we need to check if it still
      // exists.
      du_ue* u = ue_db_ptr->find_ue(ue_idx);
      if (u == nullptr) {
        return;
      }
      u->handle_rlf_detection(cause);
    });
    if (not dispatched) {
      logger.warning("ue={}: Failed to dispatch RLF detection handling", fmt::underlying(ue_index));
      rlf_triggered.store(false, std::memory_order_relaxed);
    }
  }

  du_ue_index_t             ue_index;
  du_ue_manager_repository& ue_db;
  task_executor&            ctrl_exec;
  std::atomic<bool>         rlf_triggered{false};
  ocudulog::basic_logger&   logger = ocudulog::fetch_basic_logger("DU-MNG");
};

} // namespace

// -------------

class du_ue_controller_impl::rlf_state_machine
{
public:
  rlf_state_machine(du_ue_controller_impl& ue_ctx_, const du_manager_params& cfg_) :
    ue_ctx(ue_ctx_), cfg(cfg_), release_timer(cfg.services.timers.create_unique_timer(cfg.services.du_mng_exec))
  {
  }

  void handle_rlf_detection(rlf_cause cause)
  {
    if (not is_handling_new_rlfs()) {
      // Either the RLF has been triggered or the UE is already being destroyed.
      return;
    }

    if (not cfg.f1ap.ue_mng.has_gnb_cu_ue_f1ap_id(ue_ctx.ue_index)) {
      // Ignore RLF, because the CU-CP has not yet provided a gNB-CU-UE-F1AP-ID for this UE (we need it for UE
      // context release request).
      logger.warning("ue={}, rnti={}: RLF detected but ignored. Cause: The UE still has no assigned "
                     "gnb-CU-UE-F1AP-ID",
                     ue_ctx.ue_index,
                     ue_ctx.rnti);
      return;
    }

    if (release_timer.is_running()) {
      // In case the RLF has already been triggered, check if RLF cause can be promoted in severity.

      if (cause != rlf_cause::max_mac_kos_reached and current_cause == rlf_cause::max_mac_kos_reached) {
        // RLFs due to RLC failures take priority over RLF due to MAC KOs, as they cannot be recovered from.
        current_cause = cause;
        stop_ue_drb_activity();
      }
      return;
    }

    // The release timer is not running yet. We need to store the cause and start the timer.
    current_cause    = cause;
    auto timeout_val = get_release_timeout();
    logger.warning("ue={} rnti={}: RLF detected with cause \"{}\". Timer of {} msec to release UE started...",
                   ue_ctx.ue_index,
                   ue_ctx.rnti,
                   get_rlf_cause_str(cause),
                   timeout_val.count());

    // Start timer.
    release_timer.set(timeout_val, [this](timer_id_t tid) { trigger_ue_release(); });
    release_timer.run();

    // Stop traffic in case of RLC-initiated RLF.
    if (cause != rlf_cause::max_mac_kos_reached) {
      stop_ue_drb_activity();
    }
  }

  void handle_crnti_ce_detection()
  {
    if (release_timer.is_running() and current_cause == rlf_cause::max_mac_kos_reached) {
      // If the RLF was not due to MAC KOs, a C-RNTI CE is not enough to cancel the RLF.
      release_timer.stop();
      logger.info("ue={}: RLF timer reset. Cause: C-RNTI CE was received for the UE", fmt::underlying(ue_ctx.ue_index));
    }
  }

  bool deactivate()
  {
    if (release_timer.is_valid()) {
      release_timer.reset();
      return true;
    }
    return false;
  }

private:
  bool is_handling_new_rlfs() const
  {
    return release_timer.is_valid() and not ue_ctx.cond_mobility.is_success_access_required() and
           current_cause != rlf_cause::rlc_protocol_failure and current_cause != rlf_cause::max_rlc_retxs_reached;
  }

  std::chrono::milliseconds get_release_timeout() const
  {
    // Note: Between an RLF being detected and the UE being released, the DU manager will wait for enough time to allow
    // the UE to perform C-RNTI CE (t310) and/or RRC re-establishment (t311).
    // Note: When the UE is initially created, it does not yet have a SRB2+DRB configured, so we do not need to account
    // for the t311 in the RLF timer, as the UE won't try to do RRC re-establishment at that stage.
    const auto& ue_timers = cfg.ran.cells[ue_ctx.pcell_index].si.ue_timers_and_constants;

    bool has_srb2_and_drb = ue_ctx.bearers.srbs().contains(srb_id_t::srb2) and not ue_ctx.bearers.drbs().empty();
    return has_srb2_and_drb ? ue_timers.t310 + ue_timers.t311 : ue_timers.t310;
  }

  void trigger_ue_release()
  {
    logger.info("ue={}: RLF timer expired with cause=\"{}\". Requesting a UE release...",
                fmt::underlying(ue_ctx.ue_index),
                get_rlf_cause_str(*current_cause));

    // Request UE release to the CU.
    using cause_type = f1ap_ue_context_release_request::cause_type;
    cause_type cause = *current_cause == rlf_cause::max_mac_kos_reached ? cause_type::rlf_mac : cause_type::rlf_rlc;
    cfg.f1ap.ue_mng.handle_ue_context_release_request(f1ap_ue_context_release_request{ue_ctx.ue_index, cause});

    // Stop handling of RLFs, so that no new RLFs are triggered after the UE is scheduled for release.
    deactivate();
  }

  void stop_ue_drb_activity()
  {
    // We are at a point of no return for this UE. Disable DRB traffic (not RLFs because we still the RLF timer to
    // trigger).
    // Note: We use an async task rather than just an execute call, to ensure that this task is not dispatched after
    // the UE has already been deleted.
    ue_ctx.schedule_async_task(ue_ctx.handle_rb_stop_request(false));
  }

  du_ue_controller_impl&   ue_ctx;
  const du_manager_params& cfg;
  ocudulog::basic_logger&  logger = ocudulog::fetch_basic_logger("DU-MNG");

  std::optional<rlf_cause> current_cause;
  unique_timer             release_timer;
};

// -------------

du_ue_controller_impl::du_ue_controller_impl(const du_ue_context&         context_,
                                             du_ue_manager_repository&    ue_db_,
                                             const du_manager_params&     cfg_,
                                             ue_ran_resource_configurator ue_ran_res_) :
  du_ue(context_, std::move(ue_ran_res_)),
  ue_db(ue_db_),
  cfg(cfg_),
  rlf_handler(std::make_unique<rlf_state_machine>(*this, cfg)),
  mac_rlf_notifier(std::make_unique<mac_rlf_du_adapter>(ue_index, ue_db)),
  rlc_rlf_notifier(std::make_unique<rlc_rlf_du_adapter>(ue_index, ue_db, cfg.services.du_mng_exec))
{
}

du_ue_controller_impl::~du_ue_controller_impl() {}

void du_ue_controller_impl::disable_rlf_detection()
{
  if (rlf_handler->deactivate()) {
    logger.debug("ue={}: Disabled RLF detection", fmt::underlying(ue_index));
  }
}

async_task<void> du_ue_controller_impl::handle_activity_stop_request(bool stop_srbs)
{
  // Disable RLF detections.
  disable_rlf_detection();

  return handle_rb_stop_request(stop_srbs);
}

async_task<void> du_ue_controller_impl::handle_rb_stop_request(bool stop_srbs)
{
  // Disable RBs
  if (stop_srbs) {
    logger.debug("ue={}: Stopping SRB and DRB traffic...", ue_index);
  } else {
    logger.debug("ue={}: Stopping DRB traffic...", ue_index);
  }

  return launch_async([this, stop_srbs](coro_context<async_task<void>>& ctx) {
    CORO_BEGIN(ctx);

    // Before disconnecting the SRBs, give their RLC a chance to flush any pending STATUS PDU (e.g. the ACK for the last
    // received uplink). Otherwise, when the UE is released without an RRC Release (switch-off detach), the UE's
    // t-PollRetransmit would expire and trigger spurious SRs and a RACH carrying a C-RNTI MAC CE for an already-removed
    // context.
    if (stop_srbs) {
      CORO_AWAIT(flush_srb_tx_buffers());
    }

    // Disconnect bearers from within the UE execution context.
    CORO_AWAIT(disconnect_bearers(stop_srbs));

    CORO_RETURN();
  });
}

async_task<void> du_ue_controller_impl::disconnect_bearers(bool stop_srbs)
{
  return run_in_ue_executor([this, stop_srbs]() {
    // > Disconnect all DRBs.
    for (const auto& drb_pair : bearers.drbs()) {
      du_ue_drb& drb = *drb_pair.second;
      drb.stop();
    }

    // > Disconnect SRBs.
    if (stop_srbs) {
      for (du_ue_srb& srb : bearers.srbs()) {
        srb.stop();
      }
    }

    if (stop_srbs) {
      logger.info("ue={}: SRB and DRB traffic stopped", fmt::underlying(ue_index));
    } else {
      logger.info("ue={}: DRB traffic stopped", fmt::underlying(ue_index));
    }
  });
}

async_task<void> du_ue_controller_impl::flush_srb_tx_buffers()
{
  return launch_async([this, sig = std::make_shared<manual_event_flag>(), timer = unique_timer{}](
                          coro_context<async_task<void>>& ctx) mutable {
    CORO_BEGIN(ctx);

    {
      // Count the SRBs whose TX buffer we want flushed.
      unsigned nof_srbs = 0;
      for (du_ue_srb& srb : bearers.srbs()) {
        static_cast<void>(srb);
        ++nof_srbs;
      }
      if (nof_srbs == 0) {
        CORO_EARLY_RETURN();
      }

      auto           remaining = std::make_shared<unsigned>(nof_srbs);
      task_executor* exec      = &cfg.services.du_mng_exec;

      // Arm the guard timeout. Whichever fires first (all SRBs drained or timeout) completes the flush.
      timer = cfg.services.timers.create_unique_timer(cfg.services.du_mng_exec);
      timer.set(srb_tx_flush_timeout, [sig](timer_id_t /*tid*/) { sig->set(); });
      timer.run();

      // Arm a one-shot drain notification on each SRB. The callback may be invoked from an internal RLC executor,
      // so it hops to the DU manager executor, where sig/remaining are operated on in a serialized manner.
      for (du_ue_srb& srb : bearers.srbs()) {
        srb.rlc_bearer->request_tx_buffer_empty_notification([sig, remaining, exec]() {
          static_cast<void>(exec->defer([sig, remaining]() {
            if (*remaining > 0 && --(*remaining) == 0) {
              sig->set();
            }
          }));
        });
      }
    }

    CORO_AWAIT(*sig);

    CORO_RETURN();
  });
}

async_task<void> du_ue_controller_impl::handle_drb_stop_request(span<const drb_id_t> drbs_to_stop)
{
  if (drbs_to_stop.empty()) {
    return launch_no_op_task();
  }

  // Cannot pass span to executor, otherwise, we will have a dangling pointer.
  std::vector<drb_id_t> drbs_to_stop_cpy(drbs_to_stop.begin(), drbs_to_stop.end());

  return run_in_ue_executor([this, drbs_to_stop_cpy = std::move(drbs_to_stop_cpy)]() {
    // > Subset of DRBs will be stopped.
    const auto& ue_drbs = bearers.drbs();
    for (drb_id_t drb_id : drbs_to_stop_cpy) {
      auto it = ue_drbs.find(drb_id);
      if (it == ue_drbs.end()) {
        logger.warning("ue={}: Failed to stop {} activity. Cause: DRB not found", fmt::underlying(ue_index), drb_id);
        continue;
      }
      it->second->stop();
      logger.debug("ue={}: DRB {} traffic was stopped", fmt::underlying(ue_index), drb_id);
    }
  });
}

void du_ue_controller_impl::handle_rlf_detection(rlf_cause cause)
{
  rlf_handler->handle_rlf_detection(cause);
}

void du_ue_controller_impl::handle_crnti_ce_detection()
{
  rlf_handler->handle_crnti_ce_detection();
}

async_task<void> du_ue_controller_impl::run_in_ue_executor(unique_task task)
{
  auto log_dispatch_retry = [this]() {
    logger.warning("ue={}: Postpone dispatching of control task to executor. Cause: Task queue is full",
                   fmt::underlying(ue_index));
  };

  return launch_async([this, task = std::move(task), log_dispatch_retry](coro_context<async_task<void>>& ctx) {
    CORO_BEGIN(ctx);

    // Sync with UE control executor to run provided task.
    CORO_AWAIT(
        defer_on_blocking(cfg.services.ue_execs.ctrl_executor(ue_index), cfg.services.timers, log_dispatch_retry));
    task();

    // Sync with remaining UE executors, as there might be still pending tasks dispatched to those.
    // TODO: use when_all awaiter
    CORO_AWAIT(defer_on_blocking(
        cfg.services.ue_execs.mac_ul_pdu_executor(ue_index), cfg.services.timers, log_dispatch_retry));
    CORO_AWAIT(defer_on_blocking(
        cfg.services.ue_execs.f1u_dl_pdu_executor(ue_index), cfg.services.timers, log_dispatch_retry));

    // Sync with rlc-lower executor, as there might be some timer stop pending.
    CORO_AWAIT(defer_on_blocking(
        cfg.services.cell_execs.rlc_lower_executor(pcell_index), cfg.services.timers, log_dispatch_retry));

    // Return back to DU manager executor.
    CORO_AWAIT(defer_on_blocking(cfg.services.du_mng_exec, cfg.services.timers, log_dispatch_retry));

    CORO_RETURN();
  });
}
