// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "configured_grant_scheduler_base.h"
#include "../cell/resource_grid.h"
#include "../support/bwp_helpers.h"
#include "../support/repetition_helpers.h"
#include "../support/sch_pdu_builder.h"
#include "../uci_scheduling/uci_allocator_impl.h"
#include "cg_sched_helpers.h"

using namespace ocudu;

configured_grant_scheduler_base::configured_grant_scheduler_base(const cell_configuration& cell_cfg_,
                                                                 uci_allocator&            uci_alloc_,
                                                                 ue_repository&            ues_) :
  cell_cfg(cell_cfg_), uci_alloc(uci_alloc_), ues(ues_), logger(ocudulog::fetch_basic_logger("SCHED"))
{
  // Pre-reserve space for the UEs that will be added.
  // Note: The list is cleared every slot, so it generally holds far fewer UEs than the cell can have contexts for.
  updated_ues.reserve(cell_cfg.max_nof_ue_contexts);
}

const ue_cell* configured_grant_scheduler_base::get_ue_cell(rnti_t rnti) const
{
  const auto* u = ues.find_by_rnti(rnti);
  if (u != nullptr) {
    return u->find_cell(cell_cfg.cell_index);
  }
  return nullptr;
}

void configured_grant_scheduler_base::update_harq_reservation(const ue_cell_configuration& ue_cfg) const
{
  auto* u = ues.find_by_rnti(ue_cfg.crnti);
  if (u == nullptr) {
    return;
  }
  auto* ue_cc = u->find_cell(cell_cfg.cell_index);
  if (ue_cc == nullptr) {
    return;
  }

  // A UE may legitimately have no CG configured: CG is DRB-gated, so every UE goes through at least one
  // reconfiguration without it before CG is set up, and a reconfiguration may also remove it. In those cases no CG
  // HARQ process is reserved, which also releases any reservation made by a previous configuration.
  const unsigned nof_cg_reserved =
      has_cg_grant_cfg(ue_cfg) ? ue_cfg.init_bwp().ul.ded()->cg_cfg->nof_harq_processes : 0U;

  ue_cc->harqs.reconfigure(ue_cc->harqs.nof_dl_harqs(), ue_cc->harqs.nof_ul_harqs(), {}, {}, nof_cg_reserved);
}

void configured_grant_scheduler_base::rem_ue_from_updated_ues(rnti_t rnti)
{
  auto it = std::find(updated_ues.begin(), updated_ues.end(), rnti);
  if (it != updated_ues.end()) {
    std::swap(*it, updated_ues.back());
    updated_ues.pop_back();
  }
}

void configured_grant_scheduler_base::run_slot(cell_resource_allocator& res_alloc)
{
  // For UEs whose CG configuration was recently added/updated, pre-reserve their CG PUSCH resources over the whole
  // resource grid, so that dynamic PUSCH grants scheduled in advance do not use these resources.
  reserve_updated_ues_resources(res_alloc);

  // Only pre-reserve in the farthest slot in the grid, as the previous part of the grid has been filled in earlier
  // calls to this function.
  reserve_slot_cg_resources(res_alloc[res_alloc.max_ul_slot_alloc_delay]);

  // We only allocate CG PUSCH for the current slot; else, we incur the possibility that the PUSCH gets allocated before
  // the PUCCH.
  static constexpr unsigned look_ahead_alloc_slots = 0U;
  allocate_slot_cg_opportunities(res_alloc[look_ahead_alloc_slots]);
}

void configured_grant_scheduler_base::stop()
{
  updated_ues.clear();
  periodic_pusch_slot_wheel.clear();
}

void configured_grant_scheduler_base::reserve_updated_ues_resources(cell_resource_allocator& res_alloc)
{
  // For all UEs whose CG config has been recently updated, reserve their CG resources up until one slot before the
  // farthest slot in the resource grid (the farthest slot is handled by reserve_slot_cg_resources()).
  for (const rnti_t rnti : updated_ues) {
    const ue_cell* ue_cc = get_ue_cell(rnti);
    if (ue_cc == nullptr) {
      logger.error("rnti={}: UE for which CG resources are being reserved was not found", rnti);
      continue;
    }

    for (unsigned n = 0; n != res_alloc.max_ul_slot_alloc_delay; ++n) {
      cell_slot_resource_allocator& slot_alloc = res_alloc[n];
      if (periodic_pusch_slot_wheel.contains(slot_alloc.slot, rnti)) {
        reserve_cg_resources(slot_alloc, *ue_cc);
      }
    }
  }

  // Clear the list of updated UEs.
  updated_ues.clear();
}

void configured_grant_scheduler_base::reserve_slot_cg_resources(cell_slot_resource_allocator& slot_alloc) const
{
  for (const rnti_t rnti : periodic_pusch_slot_wheel[slot_alloc.slot]) {
    const ue_cell* ue_cc = get_ue_cell(rnti);
    if (ue_cc == nullptr) {
      continue;
    }
    reserve_cg_resources(slot_alloc, *ue_cc);
  }
}

void configured_grant_scheduler_base::reserve_cg_resources(cell_slot_resource_allocator& slot_alloc,
                                                           const ue_cell&                ue_cc) const
{
  // Skip if UL is not enabled in this slot (e.g., TDD DL slot, or the slot falls in the UL measurement gap window).
  if (not ue_cc.is_ul_enabled(slot_alloc.slot)) {
    return;
  }

  if (not cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common.has_value()) {
    return;
  }
  const auto& pusch_td_list = cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common->pusch_td_alloc_list;

  const ue_conf_grant_state_manager& cg_state_mng = ue_cc.get_conf_grant_state_manager();

  // Compute CRBs: CG PUSCH uses non-interleaved VRB-to-PRB mapping, so VRBs = PRBs.
  const bwp_configuration& ul_bwp_cfg = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params;
  const crb_interval       crbs       = prb_to_crb(ul_bwp_cfg, cg_state_mng.get_vrbs().convert_to<prb_interval>());

  // Mark the CG PUSCH resources as allocated in the UL resource grid.
  // NOTE: the validity of the TD allocation w.r.t. pusch_td_list has been verified in the config validator.
  slot_alloc.ul_res_grid.fill(
      grant_info{ul_bwp_cfg.scs, pusch_td_list[cg_state_mng.get_td_allocation()].symbols, crbs});
}

void configured_grant_scheduler_base::allocate_slot_cg_opportunities(cell_slot_resource_allocator& slot_alloc)
{
  for (const rnti_t rnti : periodic_pusch_slot_wheel[slot_alloc.slot]) {
    allocate_cg_opportunity(slot_alloc, rnti);
  }
}

bool configured_grant_scheduler_base::validate_cg_opportunity(const cell_slot_resource_allocator& slot_alloc,
                                                              rnti_t                              rnti) const
{
  // Fetch UE and its cell context.
  const auto* u = ues.find_by_rnti(rnti);
  if (u == nullptr) {
    logger.error("rnti={}: CG opportunity scheduled but UE not found", rnti);
    return false;
  }

  ocudu_assert(
      u->ue_cfg_dedicated()->get_cs_rnti().has_value(), "Missing CS-RNTI for UE={} with Configured Grant", rnti);

  const auto* ue_cc = u->find_cell(cell_cfg.cell_index);
  if (ue_cc == nullptr) {
    logger.error("rnti={}: CG opportunity scheduled but UE cell not found", rnti);
    return false;
  }
  // Skip if UL is not enabled in this slot (e.g., TDD DL slot, or the slot falls in the UL measurement gap window).
  if (not ue_cc->is_ul_enabled(slot_alloc.slot)) {
    return false;
  }

  // Check that the PUSCH result list has capacity.
  if (slot_alloc.result.ul.puschs.full()) {
    logger.warning("rnti={}: CG PUSCH cannot be allocated at slot={}: PUSCH list is full", rnti, slot_alloc.slot);
    return false;
  }

  return true;
}

bool configured_grant_scheduler_base::allocate_cg_opportunity(cell_slot_resource_allocator& slot_alloc, rnti_t rnti)
{
  if (not validate_cg_opportunity(slot_alloc, rnti)) {
    return false;
  }

  // NOTE: the existence of u and ue_cc has been validated above.
  auto*                        u      = ues.find_by_rnti(rnti);
  auto*                        ue_cc  = u->find_cell(cell_cfg.cell_index);
  const ue_cell_configuration& ue_cfg = ue_cc->cfg();

  const slot_point pusch_slot = slot_alloc.slot;
  const auto&      cg_cfg     = ue_cfg.init_bwp().ul.ded()->cg_cfg.value();

  // The CG grant geometry was established when the UE was added to the wheel: from the RRC-configured grant for CG
  // Type 1, and from the activation DCI for CG Type 2.
  const ue_conf_grant_state_manager& cg_state_mng = ue_cc->get_conf_grant_state_manager();

  pusch_config_params pusch_params = build_cg_pusch_cfg_params(cell_cfg, ue_cfg, cg_state_mng.get_td_allocation());
  // The HARQ-ACK bits are the only element of pusch_params that need to be updated at scheduling time.
  pusch_params.nof_harq_ack_bits = uci_alloc.get_scheduled_pdsch_counter_in_ue_uci(pusch_slot, u->crnti);

  static constexpr unsigned nof_harq_retx = 0;
  const harq_id_t           h_id =
      get_cg_harq_id(pusch_slot, pusch_params.symbols.start(), cg_cfg.periodicity, cg_cfg.nof_harq_processes);
  const unsigned cg_harq_timeout = cg_configuration::configured_grant_timer * static_cast<unsigned>(cg_cfg.periodicity);
  auto h_ul = ue_cc->harqs.alloc_ul_harq(pusch_slot, nof_harq_retx, cg_harq_alloc_params{h_id, cg_harq_timeout});
  ocudu_assert(h_ul.has_value(), "Failed to allocate UL HARQ id={}", fmt::underlying(h_id));

  // NOTE: the CG PUSCH RBs and symbols have already been pre-reserved in the UL resource grid, either by
  // reserve_slot_cg_resources() when this slot entered the resource grid, or by reserve_updated_ues_resources() right
  // after the UE was added; hence, no collision check nor grid fill is needed here.

  // Fill UL scheduling result.
  ul_sched_info& sched_info = slot_alloc.result.ul.puschs.emplace_back();

  // Configured Grant repetitions are not currently supported.
  constexpr unsigned rep_idx = 0U;
  build_pusch_cs_rnti(sched_info.pusch_cfg,
                      u->ue_cfg_dedicated()->get_cs_rnti().value(),
                      pusch_params,
                      {sch_mcs_index{cg_state_mng.get_mcs()}, cg_state_mng.get_tbs()},
                      ue_cfg,
                      ue_cc->active_bwp(),
                      cg_state_mng.get_vrbs(),
                      get_cg_repetition_rv(cg_cfg.rep, rep_idx),
                      h_ul.value().id());

  // Check if there is any UCI grant allocated on the PUCCH that can be moved to the PUSCH.
  constexpr bool configured_grant = true;
  uci_alloc.multiplex_uci_on_pusch(sched_info, slot_alloc, ue_cfg, pusch_params.aperiodic_csi, configured_grant);

  // Fill decision context (informational; not forwarded to the PHY).
  sched_info.context.ue_index = u->ue_index;
  // Not applicable for a CG occasion, which carries no PDCCH of its own.
  sched_info.context.ss_id = to_search_space_id(0);
  // Not applicable for a CG occasion; k2 is only used for the CG Type 2 activation.
  sched_info.context.k2 = 0;
  // With CG, the periodic allocated grants always contained new-tx.
  sched_info.context.nof_retxs  = nof_harq_retx;
  sched_info.context.nof_oh_prb = pusch_params.nof_oh_prb;

  // NOTE 1: Do not reset the SR here, as it might be needed for SRB, which we exclude from CG.
  // NOTE 2: We should call ue_logical_channel_repository::handle_ul_grant() here, but that would not be safe, as we
  // might wrongly update the SRB in that. Unless we defined by design that SRBs are mapped to a specific LCG (not
  // defined by the standard), we should skip updating the LCG repository.

  on_cg_pusch_allocated(*u, pusch_slot);

  return true;
}
