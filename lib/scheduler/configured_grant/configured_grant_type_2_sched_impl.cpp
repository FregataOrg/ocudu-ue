// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../scheduler/support/dci_builder.h"
#include "../cell/resource_grid.h"
#include "../pdcch_scheduling/pdcch_resource_allocator.h"
#include "../support/bwp_helpers.h"
#include "../support/dmrs_helpers.h"
#include "../support/mcs_tbs_calculator.h"
#include "../support/repetition_helpers.h"
#include "../support/sch_pdu_builder.h"
#include "../uci_scheduling/uci_allocator_impl.h"
#include "cg_type2_resource_manager.h"
#include "configured_grant_type2_sched_impl.h"
#include "ocudu/ran/csi_report/csi_report_config_helpers.h"
#include "ocudu/ran/direct_current_offset.h"
#include "ocudu/scheduler/support/rb_helper.h"
#include <optional>

using namespace ocudu;

static harq_id_t get_harq_id(slot_point                      pusch_slot,
                             unsigned                        symbol,
                             cg_configuration::periodicity_t periodicity,
                             uint8_t                         nof_harq_processes)
{
  // As per TS 38.321, Section 5.4.1.
  const unsigned current_symbol =
      static_cast<unsigned>(pusch_slot.system_slot()) * NOF_OFDM_SYM_PER_SLOT_NORMAL_CP + symbol;
  const unsigned periodicity_sym = static_cast<unsigned>(periodicity) * NOF_OFDM_SYM_PER_SLOT_NORMAL_CP;
  return to_harq_id((current_symbol / periodicity_sym) % nof_harq_processes);
}

configured_grant_type2_sched_impl::configured_grant_type2_sched_impl(const cell_configuration& cell_cfg_,
                                                                     uci_allocator&            uci_alloc_,
                                                                     pdcch_resource_allocator& pdcch_alloc_,
                                                                     ue_repository&            ues_) :
  cell_cfg(cell_cfg_),
  uci_alloc(uci_alloc_),
  pdcch_sch(pdcch_alloc_),
  res_mng(cell_cfg),
  ues(ues_),
  logger(ocudulog::fetch_basic_logger("SCHED"))
{
  // NOF_SLOTS_PER_HYPER_SYSTEM_FRAME % max_cg_slot_periodicity = 0, no need to adjust the wheel size to a value
  // different from max_cg_slot_periodicity.
  periodic_pusch_slot_wheel.resize(max_cg_slot_periodicity);

  // Pre-reserve space for the UEs that will be added.
  updated_ues.reserve(MAX_NOF_DU_UES);

  ues_pending_activation.reserve(MAX_NOF_DU_UES);
}

const search_space_info*
configured_grant_type2_sched_impl::get_cg_activation_search_space(const ue_cell_configuration& ue_cfg) const
{
  // The CG Type 2 activation DCI is scrambled with the CS-RNTI, which a UE only monitors unconditionally in a
  // UE-specific SearchSpace or in a Type3 common SearchSpace, both configured in PDCCH-Config (TS 38.213,
  // Section 10.1). The common SearchSpaces of PDCCH-ConfigCommon are not usable: CS-RNTI monitoring there is granted
  // only in slots where the UE also monitors SI-RNTI, RA-RNTI, MsgB-RNTI or P-RNTI, which the scheduler cannot target.
  for (const sched_search_space_config* ss_cfg : ue_cfg.init_bwp().dl.pdcch().search_spaces()) {
    if (not ss_cfg->cfg().is_common_search_space()) {
      return &ue_cfg.search_space(ss_cfg->cfg().get_id());
    }
  }
  return nullptr;
}

const ue_cell_configuration* configured_grant_type2_sched_impl::get_ue_cfg(rnti_t rnti) const
{
  auto* u = ues.find_by_rnti(rnti);
  if (u != nullptr) {
    const auto* ue_cc = u->find_cell(cell_cfg.cell_index);
    if (ue_cc != nullptr) {
      return &ue_cc->cfg();
    }
  }
  return nullptr;
}

void configured_grant_type2_sched_impl::update_harq_reservation(const ue_cell_configuration& ue_cfg) const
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
  const auto*    ul_ded = ue_cfg.init_bwp().ul.ded();
  const unsigned nof_cg_reserved =
      (ul_ded != nullptr and ul_ded->cg_cfg.has_value()) ? ul_ded->cg_cfg->nof_harq_processes : 0U;

  ue_cc->harqs.reconfigure(ue_cc->harqs.nof_dl_harqs(), ue_cc->harqs.nof_ul_harqs(), {}, {}, nof_cg_reserved);
}

void configured_grant_type2_sched_impl::add_ue_to_wheel(const ue_cell_configuration& ue_cfg,
                                                        unsigned                     time_domain_offset,
                                                        unsigned                     period_slots)
{
  auto* u = ues.find_by_rnti(ue_cfg.crnti);
  if (u == nullptr) {
    logger.error("rnti={}: UE not found in the CG scheduler UEs repo", ue_cfg.crnti);
    return;
  }

  if (ue_cfg.init_bwp().ul.ded() == nullptr or not ue_cfg.init_bwp().ul.ded()->cg_cfg.has_value()) {
    return;
  }

  // Fill the slot wheel at every slot where a CG PUSCH opportunity occurs.
  for (unsigned wheel_offset = time_domain_offset; wheel_offset < max_cg_slot_periodicity;
       wheel_offset += period_slots) {
    auto& slot_wheel = periodic_pusch_slot_wheel[wheel_offset];

    if (std::find(slot_wheel.begin(), slot_wheel.end(), ue_cfg.crnti) != slot_wheel.end()) {
      logger.error("rnti={}: CG grant already present in slot wheel at offset={}", ue_cfg.crnti, wheel_offset);
      continue;
    }
    slot_wheel.push_back(ue_cfg.crnti);
  }

  // Register the UE in the list of recently updated UEs, so that its CG resources get pre-reserved over the whole
  // resource grid at the next run_slot().
  updated_ues.push_back(ue_cfg.crnti);
}

void configured_grant_type2_sched_impl::rem_ue(const ue_cell_configuration& ue_cfg)
{
  const auto* u = ues.find_by_rnti(ue_cfg.crnti);
  if (u == nullptr) {
    logger.error("rnti={}: UE not found in the CG scheduler UEs repo during UE removal", ue_cfg.crnti);
    return;
  }

  if (ue_cfg.init_bwp().ul.ded() == nullptr or not ue_cfg.init_bwp().ul.ded()->cg_cfg.has_value()) {
    return;
  }

  // UE only added to the UEs pending activation list.
  auto ue_to_rem_it =
      std::find_if(ues_pending_activation.begin(),
                   ues_pending_activation.end(),
                   [ue_idx = u->ue_index](const ue_pending_activation& ue_it) { return ue_idx == ue_it.ue_index; });
  if (ue_to_rem_it != ues_pending_activation.end()) {
    std::swap(*ue_to_rem_it, ues_pending_activation.back());
    ues_pending_activation.pop_back();
  }

  // Remove UE from updated UEs list.
  auto rnti_to_rem_it = std::find(updated_ues.begin(), updated_ues.end(), ue_cfg.crnti);
  if (rnti_to_rem_it != updated_ues.end()) {
    std::swap(*rnti_to_rem_it, updated_ues.back());
    updated_ues.pop_back();
  }

  auto ue_info_to_rem = ues_grant_info.find(u->ue_index);
  if (ue_info_to_rem == ues_grant_info.end()) {
    // UE hasn't started yet the activation process and hasn't been added yet to the periodic wheel, we can safely
    // return here.
    return;
  }

  // Return the CG resource acquired at activation time to the resource manager pool. Note that UEs whose activation
  // already timed out have been released by ues_resource_release(), which also erased their grant info; those return
  // above, so the resource cannot be deallocated twice.
  res_mng.deallocate_resource(ue_info_to_rem->activation_slot, ue_info_to_rem->resource_id);

  // Remove the UE from the periodic wheel using the CG period recorded at activation time, so that the entries removed
  // are exactly the ones add_ue_to_wheel() inserted, even if the UE has since been reconfigured with a new period.
  const unsigned time_domain_offset = ue_info_to_rem->activation_slot.count() % periodic_pusch_slot_wheel.size();
  rem_ue_from_periodic_wheel(time_domain_offset, ue_info_to_rem->period_slots, ue_cfg.crnti);

  // This is the case of UEs that started the activation, which, however, failed; they had been already removed from the
  // periodic wheel.
  ues_grant_info.erase(u->ue_index);
}

void configured_grant_type2_sched_impl::add_reconf_ue(const ue_cell_configuration& new_ue_cfg,
                                                      const ue_cell_configuration* old_ue_cfg)
{
  if (old_ue_cfg == nullptr) {
    update_harq_reservation(new_ue_cfg);
    return;
  }

  const auto* new_ul_ded = new_ue_cfg.init_bwp().ul.ded();
  const auto* old_ul_ded = old_ue_cfg->init_bwp().ul.ded();

  // With CG type2, the UE needs to go through new activation, removing the UE is needed to clean all previous UE state.
  rem_ue(*old_ue_cfg);

  if (new_ul_ded != nullptr and old_ul_ded != nullptr and new_ul_ded->cg_cfg.has_value() and
      old_ul_ded->cg_cfg.has_value() and new_ul_ded->cg_cfg.value() == old_ul_ded->cg_cfg.value()) {
    // CG configuration unchanged — nothing to do.
    return;
  }

  update_harq_reservation(new_ue_cfg);
}

void configured_grant_type2_sched_impl::run_slot(cell_resource_allocator& cell_alloc)
{
  static constexpr unsigned look_ahead_alloc_slots = 0U;
  auto&                     pdcch_alloc            = cell_alloc[look_ahead_alloc_slots];
  const slot_point          pdcch_slot             = pdcch_alloc.slot;

  // Release resources of UEs that initiated activation, but didn't ack the DCI reception or started CG transmission.
  // These UEs will be re-activated below.
  ues_resource_release(pdcch_slot);

  // Scan the UEs that are ready for activation and allocate the activation DCI.
  run_ues_activation(pdcch_alloc);

  // For UEs whose CG configuration was recently added/updated, pre-reserve their CG PUSCH resources over the whole
  // resource grid, so that dynamic PUSCH grants scheduled in advance do not use these resources.
  reserve_updated_ues_resources(cell_alloc);

  // Only pre-reserve in the farthest slot in the grid, as the previous part of the grid has been filled in earlier
  // calls to this function.
  reserve_slot_cg_resources(cell_alloc[cell_alloc.max_ul_slot_alloc_delay]);

  // We only allocate CG PUSCH for the current slot; else, we incur the possibility that the PUSCH gets allocated before
  // the PUCCH.

  allocate_slot_cg_opportunities(cell_alloc[look_ahead_alloc_slots]);
}

void configured_grant_type2_sched_impl::reserve_updated_ues_resources(cell_resource_allocator& res_alloc)
{
  // For all UEs whose CG config has been recently updated, reserve their CG resources up until one slot before the
  // farthest slot in the resource grid (the farthest slot is handled by reserve_slot_cg_resources()).
  for (const rnti_t rnti : updated_ues) {
    const ue_cell_configuration* ue_cfg = get_ue_cfg(rnti);
    if (ue_cfg == nullptr) {
      logger.error("rnti={}: UE for which CG resources are being reserved was not found", rnti);
      continue;
    }

    for (unsigned n = 0; n != res_alloc.max_ul_slot_alloc_delay; ++n) {
      cell_slot_resource_allocator& slot_alloc = res_alloc[n];
      const auto&                   rnti_list  = periodic_pusch_slot_wheel[slot_alloc.slot.to_uint()];
      if (std::find(rnti_list.begin(), rnti_list.end(), rnti) != rnti_list.end()) {
        reserve_cg_resources(slot_alloc, *ue_cfg);
      }
    }
  }

  // Clear the list of updated UEs.
  updated_ues.clear();
}

void configured_grant_type2_sched_impl::reserve_slot_cg_resources(cell_slot_resource_allocator& slot_alloc) const
{
  const auto& rnti_list = periodic_pusch_slot_wheel[slot_alloc.slot.to_uint()];
  for (const rnti_t rnti : rnti_list) {
    const ue_cell_configuration* ue_cfg = get_ue_cfg(rnti);
    if (ue_cfg == nullptr) {
      continue;
    }
    reserve_cg_resources(slot_alloc, *ue_cfg);
  }
}

void configured_grant_type2_sched_impl::reserve_cg_resources(cell_slot_resource_allocator& slot_alloc,
                                                             const ue_cell_configuration&  ue_cfg) const
{
  // Skip if UL is not enabled in this slot (e.g., TDD DL slot).
  if (not ue_cfg.is_ul_enabled(slot_alloc.slot, std::nullopt)) {
    return;
  }

  if (not cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common.has_value()) {
    return;
  }
  const auto& pusch_td_list = cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common->pusch_td_alloc_list;

  const auto* u = ues.find_by_rnti(ue_cfg.crnti);
  if (u == nullptr or not ues_grant_info.contains(u->ue_index)) {
    logger.error("rnti={}: CG grant information is missing while reserving resources", ue_cfg.crnti);
    return;
  }
  const ue_info& cg_grant = ues_grant_info[u->ue_index];

  // Compute CRBs: CG PUSCH uses non-interleaved VRB-to-PRB mapping, so VRBs = PRBs.
  const bwp_configuration& ul_bwp_cfg = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params;
  const crb_interval       crbs       = prb_to_crb(ul_bwp_cfg, cg_grant.vrbs.convert_to<prb_interval>());

  // Mark the CG PUSCH resources as allocated in the UL resource grid.
  slot_alloc.ul_res_grid.fill(grant_info{ul_bwp_cfg.scs, pusch_td_list[cg_grant.time_domain_allocation].symbols, crbs});
}

void configured_grant_type2_sched_impl::stop()
{
  ues_pending_activation.clear();
  updated_ues.clear();
  for (auto& sl : periodic_pusch_slot_wheel) {
    sl.clear();
  }
  // Return the CG resources still held by the activated UEs to the resource manager pool, so that the cell starts from
  // a full pool if it gets reactivated.
  for (const ue_info& cg_grant : ues_grant_info) {
    res_mng.deallocate_resource(cg_grant.activation_slot, cg_grant.resource_id);
  }
  ues_grant_info.clear();
}

pusch_config_params
configured_grant_type2_sched_impl::build_cg_pusch_cfg_params(const ue_cell_configuration& ue_cell_cfg,
                                                             uint8_t                      time_domain_allocation) const
{
  const auto& pusch_td_list = cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common->pusch_td_alloc_list;

  const auto* ul_ded = ue_cell_cfg.init_bwp().ul.ded();
  const auto& cg_cfg = ul_ded->cg_cfg.value();

  const pusch_time_domain_resource_allocation& pusch_td_cfg = pusch_td_list[time_domain_allocation];
  pusch_config_params                          pusch_params;
  pusch_params.symbols = pusch_td_cfg.symbols;

  // Build DMRS information from the CG-specific DMRS configuration.
  static constexpr unsigned nof_layers           = 1;
  static constexpr bool     are_both_cws_enabled = false;
  const dmrs_information    dmrs                 = make_dmrs_info_dedicated(pusch_td_cfg,
                                                         cell_cfg.params.pci,
                                                         cell_cfg.params.dmrs_typeA_pos,
                                                         cg_cfg.cg_dmrs_cfg,
                                                         nof_layers,
                                                         cell_cfg.params.ul_carrier.nof_ant,
                                                         are_both_cws_enabled);

  // Build PUSCH configuration parameters for TBS computation.
  pusch_params.dmrs       = dmrs;
  pusch_params.mcs_table  = cg_cfg.mcs_table;
  pusch_params.nof_layers = nof_layers;
  // TODO: Import p_pi2bpsk_present from PUSCH Config once it will have been added there.
  pusch_params.tp_pi2bpsk_present = false;
  // CG PUSCH uses CP-OFDM (no transform precoding). The mcs_table_transform_precoder field is separate.
  pusch_params.use_transform_precoder = false;
  // As per TS 38.214, Section 5.1.3.2 and 6.1.4.2, and TS 38.212, Section 7.3.1.1 and 7.3.1.2, TB scaling filed is only
  // used for DCI Format 1-0 (in the DL). Therefore, for the PUSCH this is set to 0.
  pusch_params.tb_scaling_field = 0;
  // As per TS 38.214, Section 6.1.4.2, nof_oh_prb equals xOverhead when configured; otherwise 0.
  pusch_params.nof_oh_prb = ue_cell_cfg.pusch_serving_cell_cfg() != nullptr
                                ? static_cast<unsigned>(ue_cell_cfg.pusch_serving_cell_cfg()->x_ov_head)
                                : static_cast<unsigned>(x_overhead::not_set);
  // If aperiodic CSI is configured, it is assumed that it will be carried by dynamic grants.
  pusch_params.aperiodic_csi = false;

  // NOTE: pusch_params.nof_harq_ack_bits can only be built at scheduling time, as it needs the pusch slot.
  return pusch_params;
}

void configured_grant_type2_sched_impl::allocate_slot_cg_opportunities(cell_slot_resource_allocator& slot_alloc)
{
  const auto& rnti_list = periodic_pusch_slot_wheel[slot_alloc.slot.to_uint()];
  for (const rnti_t rnti : rnti_list) {
    allocate_cg_opportunity(slot_alloc, rnti);
  }
}

bool configured_grant_type2_sched_impl::validate_cg_opportunity(const cell_slot_resource_allocator& slot_alloc,
                                                                rnti_t                              rnti) const
{
  // Fetch UE and its cell context.
  auto* u = ues.find_by_rnti(rnti);
  if (u == nullptr) {
    logger.error("rnti={}: CG opportunity scheduled but UE not found", rnti);
    return false;
  }

  ocudu_assert(
      u->ue_cfg_dedicated()->get_cs_rnti().has_value(), "Missing CS-RNTI for UE={} with Configured Grant", rnti);

  auto* ue_cc = u->find_cell(cell_cfg.cell_index);
  if (ue_cc == nullptr) {
    logger.error("rnti={}: CG opportunity scheduled but UE cell not found", rnti);
    return false;
  }
  const ue_cell_configuration& ue_cfg = ue_cc->cfg();

  // Skip if UL is not enabled in this slot (e.g., TDD DL slot).
  if (not ue_cfg.is_ul_enabled(slot_alloc.slot, std::nullopt)) {
    return false;
  }

  const slot_point pusch_slot = slot_alloc.slot;

  // Check that the PUSCH result list has capacity.
  if (slot_alloc.result.ul.puschs.full()) {
    logger.warning("rnti={}: CG PUSCH cannot be allocated at slot={}: PUSCH list is full", rnti, pusch_slot);
    return false;
  }

  return true;
}

bool configured_grant_type2_sched_impl::allocate_cg_opportunity(cell_slot_resource_allocator& slot_alloc, rnti_t rnti)
{
  if (not validate_cg_opportunity(slot_alloc, rnti)) {
    return false;
  }

  // NOTE: the existence of u and ue_cc has been validated above.
  auto*                        u      = ues.find_by_rnti(rnti);
  auto*                        ue_cc  = u->find_cell(cell_cfg.cell_index);
  const ue_cell_configuration& ue_cfg = ue_cc->cfg();

  const slot_point pusch_slot = slot_alloc.slot;
  const auto*      ul_ded     = ue_cfg.init_bwp().ul.ded();
  const auto&      cg_cfg     = ul_ded->cg_cfg.value();
  ocudu_assert(ues_grant_info.contains(u->ue_index), "UE={} not found in the UE grant info table", u->ue_index);
  const ue_info& cg_grant = ues_grant_info[u->ue_index];

  pusch_config_params pusch_params = build_cg_pusch_cfg_params(ue_cfg, cg_grant.time_domain_allocation);
  // The HARQ-ACK bits are the only element of pusch_params that need to be updated at scheduling time.
  pusch_params.nof_harq_ack_bits = uci_alloc.get_scheduled_pdsch_counter_in_ue_uci(pusch_slot, u->crnti);

  static constexpr unsigned nof_harq_retx = 0;
  const harq_id_t           h_id =
      get_harq_id(pusch_slot, pusch_params.symbols.start(), cg_cfg.periodicity, cg_cfg.nof_harq_processes);
  const unsigned cg_harq_timeout = cg_configuration::configured_grant_timer * static_cast<unsigned>(cg_cfg.periodicity);
  auto h_ul = ue_cc->harqs.alloc_ul_harq(pusch_slot, nof_harq_retx, cg_harq_alloc_params{h_id, cg_harq_timeout});
  ocudu_assert(h_ul.has_value(), "Failed to allocate UL HARQ id={}", fmt::underlying(h_id));

  // NOTE: the CG PUSCH RBs and symbols have already been pre-reserved in the UL resource grid, either by
  // reserve_slot_cg_resources() when this slot entered the resource grid, or by reserve_updated_ues_resources() right
  // after the UE was added; hence, no collision check nor grid fill is needed here.

  // The TBS was computed at DCI activation time.
  const sch_mcs_index mcs_idx{cg_grant.mcs};
  const units::bytes  tbs = cg_grant.tbs;

  // Fill UL scheduling result.
  ul_sched_info& sched_info = slot_alloc.result.ul.puschs.emplace_back();

  // Configured Grant repetitions are not currently supported.
  constexpr unsigned rep_idx = 0U;
  build_pusch_cs_rnti(sched_info.pusch_cfg,
                      u->ue_cfg_dedicated()->get_cs_rnti().value(),
                      pusch_params,
                      {mcs_idx, tbs},
                      ue_cfg,
                      ue_cc->active_bwp(),
                      cg_grant.vrbs,
                      get_cg_repetition_rv(cg_cfg.rep, rep_idx),
                      h_ul.value().id());

  // Check if there is any UCI grant allocated on the PUCCH that can be moved to the PUSCH.
  constexpr bool configured_grant = true;
  uci_alloc.multiplex_uci_on_pusch(sched_info, slot_alloc, ue_cfg, pusch_params.aperiodic_csi, configured_grant);

  // Fill decision context (informational; not forwarded to the PHY).
  sched_info.context.ue_index = u->ue_index;
  // Not applicable for CG Type 1 (no PDCCH).
  sched_info.context.ss_id = to_search_space_id(0);
  // Not applicable for CG; k2 is only used for CG type 2 activation.
  sched_info.context.k2 = 0;
  // With CG, the periodic allocated grants always contained new-tx.
  sched_info.context.nof_retxs  = nof_harq_retx;
  sched_info.context.nof_oh_prb = pusch_params.nof_oh_prb;

  // NOTE 1: Do not reset the SR here, as it might be needed for SRB, which we exclude from CG.
  // NOTE 2: We should call ue_logical_channel_repository::handle_ul_grant() here, but that would not be safe, as we
  // might wrongly update the SRB in that. Unless we defined by design that SRBs are mapped to a specific LCG (not
  // defined by the standard), we should skip updating the LCG repository.

  // Save slots at which the UE has non-zero UL pending bytes, which will be used for missing activation detection.
  if (u->logical_channels().has_ul_pending_bytes()) {
    auto it = std::find_if(
        ues_pending_activation.begin(),
        ues_pending_activation.end(),
        [ue_idx = u->ue_index](const ue_pending_activation& ue_to_rem) { return ue_idx == ue_to_rem.ue_index; });
    if (it != ues_pending_activation.end() and it->slots_expecting_crc.size() != it->slots_expecting_crc.capacity()) {
      const size_t first_available = it->slots_expecting_crc.find_first_empty();
      it->slots_expecting_crc.emplace(first_available, pusch_slot);
    }
  }

  return true;
}

void configured_grant_type2_sched_impl::notify_ue_ready_for_activation(du_ue_index_t ue_idx)
{
  auto* u = ues.find(ue_idx);
  if (u == nullptr) {
    logger.error("ue={}: UE not found in the CG scheduler UEs repo", ue_idx);
    return;
  }

  if (u->get_pcell().cfg().init_bwp().ul.cg_cfg() == nullptr) {
    // CG not configured.
    return;
  }

  if (ues_grant_info.contains(ue_idx)) {
    // The UE already holds an activated CG. This happens when a configuration-applied indication arrives with no CG
    // reconfiguration in between, as the UE is dropped from ues_pending_activation once it confirms the activation.
    // Starting a second activation here would add the UE to the periodic wheel at a second offset, doubling its CG
    // PUSCH rate, and would leak the resource acquired by the first one. A reconfiguration that actually changes the CG
    // goes through add_reconf_ue() -> rem_ue(), which erases the grant info, so the legitimate re-activation is not
    // affected by this check.
    return;
  }

  auto ue_it = std::find_if(ues_pending_activation.begin(), ues_pending_activation.end(), [ue_idx](const auto& elem) {
    return elem.ue_index == ue_idx;
  });
  if (ue_it == ues_pending_activation.end()) {
    // TODO: add reserve in the constructor.
    ues_pending_activation.emplace_back(ue_idx);
  }
}

void configured_grant_type2_sched_impl::run_ues_activation(cell_slot_resource_allocator& pdcch_alloc)
{
  const slot_point sl = pdcch_alloc.slot;

  if (not cell_cfg.is_dl_enabled(sl)) {
    return;
  }

  for (auto& u : ues_pending_activation) {
    // Activate UEs with no activation outstanding: either they have never been activated, or a previous attempt was
    // abandoned by release_ue_activation() because the UE gave no sign of having received the activation DCI.
    if (not u.activation_triggered) {
      bool cg_activated = activate_ue(pdcch_alloc, u.ue_index);
      if (not cg_activated) {
        // Failure due to lack of PDCCH space or CG resources would block all UEs. Stop here.
        break;
      }
      u.activation_triggered  = cg_activated;
      u.activation_pdcch_slot = sl;
    }
  }
}

void configured_grant_type2_sched_impl::ues_resource_release(slot_point slot)
{
  // A UE that had CG PUSCH occasions allocated while it had UL data to send, and for which no CRC indication was ever
  // reported for any of them, likely never received the activation DCI; release its resources prior to activating it
  // again. Note that a CRC of either OK or KO confirms the activation, since both mean the UE did transmit.
  for (auto& u : ues_pending_activation) {
    if (not u.activation_triggered) {
      continue;
    }

    // An outstanding activation implies that activate_ue() recorded the UE grant info.
    auto ue_to_reset = ues_grant_info.find(u.ue_index);
    ocudu_assert(ue_to_reset != ues_grant_info.end(), "UE={} not found in the UE grant info table", u.ue_index);

    // Note: iterate by index rather than by iterator, since erase() trims the trailing empty slots of the container
    // and would invalidate the loop's end bound.
    for (size_t i = 0; i != u.slots_expecting_crc.capacity(); ++i) {
      if (u.slots_expecting_crc.contains(i) and slot > u.slots_expecting_crc[i] + max_expected_crc_delay) {
        ++u.missed_grants_cnt;
        (void)u.slots_expecting_crc.erase(i);
      }
    }

    if (u.missed_grants_cnt < u.max_nof_missed_crc_events) {
      continue;
    }

    // "UE missed activation" detected: the UE accumulated max_nof_missed_crc_events missing CRCs for slots in which
    // CRCs were expected.
    release_ue_activation(u);
  }
}

void configured_grant_type2_sched_impl::release_ue_activation(ue_pending_activation& u)
{
  auto ue_to_reset = ues_grant_info.find(u.ue_index);
  ocudu_assert(ue_to_reset != ues_grant_info.end(), "UE={} not found in the UE grant info table", u.ue_index);

  res_mng.deallocate_resource(ue_to_reset->activation_slot, ue_to_reset->resource_id);

  // TODO: check if the UE needs to be removed from the \ref updated_ues.

  // Remove the UE from the periodic wheel, as it will be assign a new resource and CG offset.
  const unsigned time_domain_offset = ue_to_reset->activation_slot.count() % periodic_pusch_slot_wheel.size();
  const auto     u_to_rem           = ues.find(u.ue_index);
  ocudu_assert(u_to_rem != nullptr, "UE={} not found in scheduler UE repo", u.ue_index);
  rem_ue_from_periodic_wheel(time_domain_offset, ue_to_reset->period_slots, u_to_rem->crnti);
  // Remove the UE from the grant info list and retry activation.
  ues_grant_info.erase(u.ue_index);
  u.activation_triggered  = false;
  u.activation_pdcch_slot = {};
  u.slots_expecting_crc.clear();
  // Reset the miss counter, so that the next activation attempt starts from a clean state. Without this, the UE would
  // be released again on the very next slot, as the counter would still be at its threshold.
  u.missed_grants_cnt = 0;
}

bool configured_grant_type2_sched_impl::activate_ue(cell_slot_resource_allocator& pdcch_alloc, du_ue_index_t ue_index)
{
  if (res_mng.get_nof_free_resources() == 0) {
    logger.error("ue={}: Failed to activate CG PUSCH type2. Cause: no available resources", fmt::underlying(ue_index));
    return false;
  }

  // If a UE
  const auto slot_pdcch = pdcch_alloc.slot;

  const auto& pusch_td_list = cell_cfg.params.ul_cfg_common.init_ul_bwp.pusch_cfg_common.value().pusch_td_alloc_list;

  slot_point activation_slot = {};

  // For type2 CG, the TD allocation is not defined yet at this point; the scheduler will choose the symbols that do
  // not collide with SRS. In the following, we proceed under that assumption.

  // Compute PUSCH symbols to avoid overlapping with SRS.
  const ofdm_symbol_range non_srs_symbols =
      cell_cfg.params.init_bwp.srs_cfg.srs_type_enabled != srs_type::disabled
          ? ofdm_symbol_range{0,
                              NOF_OFDM_SYM_PER_SLOT_NORMAL_CP -
                                  cell_cfg.params.init_bwp.srs_cfg.max_nof_symbols.value()}
          : ofdm_symbol_range{0, NOF_OFDM_SYM_PER_SLOT_NORMAL_CP};

  // Find k2 for which there is a CG resource available.
  std::optional<uint8_t>           candidate_td_allocation;
  std::optional<cg_type2_resource> candidate_resource;
  for (uint8_t td = 0, sz = pusch_td_list.size(); td != sz; ++td) {
    // Make sure the CG PUSCH symbols do not collide with the SRS ones
    if (pusch_td_list[td].symbols.stop() > non_srs_symbols.stop()) {
      continue;
    }

    // The Resource manager doesn't assign a resource if the slot not fully UL-enabled.
    candidate_resource = res_mng.request_resource(slot_pdcch + pusch_td_list[td].k2);
    if (candidate_resource.has_value()) {
      activation_slot = slot_pdcch + pusch_td_list[td].k2;
      candidate_td_allocation.emplace(td);
      break;
    }
  }

  // No available resources.
  if (not candidate_resource.has_value()) {
    return false;
  }
  ocudu_assert(candidate_td_allocation.has_value(), "UE={}: No TD allocation found for CG activation", ue_index);

  // Check if DCI can be allocated.
  pdcch_ul_information* pdcch = alloc_pdcch_ul_information(pdcch_alloc, ue_index);

  if (pdcch == nullptr) {
    res_mng.deallocate_resource(activation_slot, candidate_resource.value().id);
    return false;
  }

  // TODO: verify this UE exists.
  auto* u = ues.find(ue_index);
  // NOTE: existence was already validated by alloc_pdcch_ul_information(), which allocated the PDCCH in this very
  // SearchSpace; the DCI must be built against the same one, as its size depends on it.
  const search_space_info& ss_info       = *get_cg_activation_search_space(u->get_pcell().cfg());
  const unsigned           bwp_crb_start = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params.crbs.start();
  const vrb_interval       vrbs =
      rb_helper::crb_to_vrb_ul_non_interleaved(crb_interval{candidate_resource.value().crbs.start() + bwp_crb_start,
                                                            candidate_resource.value().crbs.stop() + bwp_crb_start},
                                               bwp_crb_start);

  const auto mcs = static_cast<uint8_t>(cell_cfg.params.init_bwp.cg_cfg.value().mcs);
  // The activation DCI must use the format the UE monitors in this SearchSpace, as its size is derived from it.
  if (ss_info.get_ul_dci_format() == dci_ul_format::f0_1) {
    build_dci_f0_1_cg_activation(pdcch->dci,
                                 u->get_pcell().cfg(),
                                 ss_info.cfg->get_id(),
                                 vrbs,
                                 candidate_td_allocation.value(),
                                 sch_mcs_index{mcs});
  } else {
    build_dci_f0_0_cg_activation(pdcch->dci,
                                 ss_info,
                                 cell_cfg.params.ul_cfg_common.init_ul_bwp,
                                 vrbs,
                                 candidate_td_allocation.value(),
                                 sch_mcs_index{mcs});
  }

  pusch_config_params pusch_params = build_cg_pusch_cfg_params(u->get_pcell().cfg(), candidate_td_allocation.value());
  const units::bytes  tbs          = compute_ul_tbs_unsafe(pusch_params, sch_mcs_index{mcs}, vrbs.length());

  // CG period of this UE, as opposed to the cell-level one. It is recorded in the UE grant info so that the periodic
  // wheel is later unwound with the very same period it was filled with.
  const auto ue_period_slots =
      static_cast<unsigned>(u->get_pcell().cfg().init_bwp().ul.ded()->cg_cfg.value().periodicity);

  ues_grant_info.insert(ue_index,
                        ue_info{.tbs             = tbs,
                                .mcs             = mcs,
                                .activation_slot = slot_pdcch + pusch_td_list[candidate_td_allocation.value()].k2,
                                .resource_id     = candidate_resource.value().id,
                                .vrbs            = vrbs,
                                .time_domain_allocation = candidate_td_allocation.value(),
                                .period_slots           = ue_period_slots});

  add_ue_to_wheel(u->get_pcell().cfg(), activation_slot.count() % periodic_pusch_slot_wheel.size(), ue_period_slots);
  // NOTE: the HARQ reconfiguration is done during the reconfiguration /ref add_reconf_ue(), to avoid reconfiguring the
  // HARQs while there there in-flight PUSCHs.

  return true;
}

pdcch_ul_information*
configured_grant_type2_sched_impl::alloc_pdcch_ul_information(cell_slot_resource_allocator& pdcch_alloc,
                                                              du_ue_index_t                 ue_idx)
{
  if (pdcch_alloc.result.dl.ul_pdcchs.full()) {
    // Early exit. No space for new PDCCH grants in the scheduler output.
    logger.info("ue={}: Failed to allocate CG DCI activation. Cause: Max PDCCH grants reached for slot={}",
                ue_idx,
                pdcch_alloc.slot);
    return nullptr;
  }

  ue&                          u           = ues[ue_idx];
  ue_cell&                     ue_cc       = *u.find_cell(cell_cfg.cell_index);
  const ue_cell_configuration& ue_cell_cfg = ue_cc.cfg();

  const search_space_info* ss_info = get_cg_activation_search_space(ue_cell_cfg);
  if (ss_info == nullptr) {
    logger.error("ue={}: Failed to allocate CG DCI activation. Cause: no UE-specific SearchSpace configured", ue_idx);
    return nullptr;
  }
  // Both DCI format 0_0 and 0_1 can carry the activation, as per TS 38.213, Table 10.2-1; activate_ue() builds the one
  // matching the DCI format this SearchSpace is monitored with.

  const aggregation_level aggr_lvl =
      ue_cc.get_aggregation_level(ue_cc.link_adaptation_controller().get_effective_cqi(), *ss_info, false);
  ocudu_assert(u.ue_cfg_dedicated() != nullptr and u.ue_cfg_dedicated()->get_cs_rnti().has_value(),
               "UE={} with CG config doesn't have CS-RNTI allocated",
               ue_idx);
  // The activation PDCCH must sit on the candidates the UE monitors with its CS-RNTI, not the C-RNTI ones.
  pdcch_ul_information* pdcch = pdcch_sch.alloc_ul_pdcch_ue_cs_rnti(
      pdcch_alloc, u.ue_cfg_dedicated()->get_cs_rnti().value(), ue_cell_cfg, ss_info->cfg->get_id(), aggr_lvl);

  if (pdcch == nullptr) {
    logger.info(
        "ue={} rnti={}: Failed to allocate PUSCH. Cause: No space in PDCCH.", fmt::underlying(u.ue_index), u.crnti);
  }
  return pdcch;
}

void configured_grant_type2_sched_impl::handle_error_indication(slot_point                            sl_tx,
                                                                scheduler_slot_handler::error_outcome event)
{
  if (event.pdcch_discarded) {
    // A CG occasion needs no PDCCH of its own, so the only PDCCH this scheduler puts on the grid is the activation
    // DCI. If it was discarded, the UE never learnt about the grant and will never transmit on it, so no CRC will ever
    // arrive to reveal that. Waiting for the missing-CRC detector would not help either: it only arms while the UE has
    // pending UL bytes. Invalidate the attempt now, so that run_ues_activation() retries it in this same slot.
    for (ue_pending_activation& u : ues_pending_activation) {
      if (u.activation_pdcch_slot.valid() and u.activation_pdcch_slot == sl_tx) {
        logger.info("ue={}: Retrying CG Type 2 activation. Cause: the activation PDCCH of slot={} was discarded by the "
                    "lower layers",
                    fmt::underlying(u.ue_index),
                    sl_tx);
        release_ue_activation(u);
      }
    }
  }

  // Only a discarded PUSCH means no CRC indication will be reported for the slot. When just the PDCCH was discarded,
  // the CG PUSCH still reached the PHY, so a CRC is still expected.
  if (not event.pusch_and_pucch_discarded) {
    return;
  }

  // The CG PUSCH of this slot never reached the PHY, so its missing CRC indication says nothing about whether the UE
  // received the activation. Drop the expectation, otherwise it would count towards a spurious re-activation.
  for (ue_pending_activation& u : ues_pending_activation) {
    auto it = std::find(u.slots_expecting_crc.begin(), u.slots_expecting_crc.end(), sl_tx);
    if (it != u.slots_expecting_crc.end()) {
      u.slots_expecting_crc.erase(it);
      logger.debug("ue={}: Dropped expected CG CRC for slot={}. Cause: PUSCH was discarded by the lower layers",
                   fmt::underlying(u.ue_index),
                   sl_tx);
    }
  }
}

void configured_grant_type2_sched_impl::handle_cg_activation_indication(du_ue_index_t ue_idx)
{
  const auto it =
      std::find_if(ues_pending_activation.begin(),
                   ues_pending_activation.end(),
                   [ue_idx](const ue_pending_activation& ue_to_rem) { return ue_idx == ue_to_rem.ue_index; });
  if (it == ues_pending_activation.end()) {
    // This UE has been already removed from the UE pending activation list.
    return;
  }

  logger.info("ue={}: CG activation notified", fmt::underlying(ue_idx));

  std::swap(*it, ues_pending_activation.back());
  ues_pending_activation.pop_back();
}

void configured_grant_type2_sched_impl::rem_ue_from_periodic_wheel(unsigned time_domain_offset,
                                                                   unsigned period_slots,
                                                                   rnti_t   rnti)
{
  for (unsigned wheel_offset = time_domain_offset; wheel_offset < max_cg_slot_periodicity;
       wheel_offset += period_slots) {
    auto& slot_wheel = periodic_pusch_slot_wheel[wheel_offset];

    auto* it = std::find(slot_wheel.begin(), slot_wheel.end(), rnti);
    if (it == slot_wheel.end()) {
      // It is possible that the UE hasn't been added yet to the periodic wheel, e.g., if the UE is still pending
      // activation.
      continue;
    }

    // Swap with last element and pop for O(1) removal.
    std::swap(*it, slot_wheel.back());
    slot_wheel.pop_back();
  }
}
