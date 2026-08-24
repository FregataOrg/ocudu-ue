// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../config/cell_configuration.h"
#include "../ue_context/ue_repository.h"
#include "cg_type2_resource_manager.h"
#include "configured_grant_scheduler.h"
#include "ocudu/adt/slotted_array.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ran/rnti.h"
#include "ocudu/scheduler/result/pdcch_info.h"

namespace ocudu {
class cg_type2_resource_manager;
class pucch_allocator;
class pdcch_resource_allocator;

struct cell_slot_resource_allocator;
class uci_allocator;

class configured_grant_type2_sched_impl : public configured_grant_scheduler
{
public:
  explicit configured_grant_type2_sched_impl(const cell_configuration& cell_cfg_,
                                             uci_allocator&            uci_alloc_,
                                             pdcch_resource_allocator& pdcch_alloc_,
                                             ue_repository&            ues_);

  void run_slot(cell_resource_allocator& res_alloc) override;

  void rem_ue(const ue_cell_configuration& ue_cfg) override;

  void add_reconf_ue(const ue_cell_configuration& new_ue_cfg, const ue_cell_configuration* old_ue_cfg) override;

  void notify_ue_ready_for_activation(du_ue_index_t ue_idx) override;

  void handle_cg_activation_indication(du_ue_index_t ue_idx) override;

  void handle_error_indication(slot_point sl_tx, scheduler_slot_handler::error_outcome event) override;

  /// Called on cell deactivation.
  void stop() override;

private:
  // UEs whose CG configuration has been added or updated in between the last and current slot indications. Their CG
  // resources still need to be pre-reserved over the whole resource grid.
  struct ue_pending_activation {
    explicit ue_pending_activation(du_ue_index_t ue_index_) : ue_index(ue_index_) {}

    du_ue_index_t ue_index;
    // Set once an activation DCI has been allocated for this UE and cleared when that attempt is abandoned, so that
    // run_ues_activation() knows whether an activation is still outstanding.
    bool activation_triggered = false;
    // Slot in which the activation PDCCH was allocated. Needed to detect that the activation DCI never reached the UE,
    // because the lower layers discarded the PDCCHs of that slot.
    slot_point activation_pdcch_slot;

    // Number of PUSCH occasions for which an expected CRC indication never arrived. Reset when the activation attempt
    // is abandoned, so that each attempt starts from a clean state.
    unsigned missed_grants_cnt = 0;

    // [Implementation-defined] After 5 PUSCH grants expecting non-DTX CRC, we assume the UE hasn't received the
    // activation DCI.
    static constexpr unsigned max_nof_missed_crc_events = 5U;
    // Container that stores the slot_points at which the GNB expects CRC indications; missing these without activation
    // confirmation may indicate the UE never receives the DCI for CG activation. Entries are removed either when the
    // corresponding CRC arrives or when they expire, and their position carries no meaning.
    slotted_array<slot_point, max_nof_missed_crc_events> slots_expecting_crc;
  };

  // Helper to fetch a UE cell config by RNTI.
  const ue_cell_configuration* get_ue_cfg(rnti_t rnti) const;

  // Returns the SearchSpace in which the CG Type 2 activation DCI must be sent, or nullptr if the UE has no suitable
  // one configured.
  const search_space_info* get_cg_activation_search_space(const ue_cell_configuration& ue_cfg) const;

  // Adds a UE's CG grant positions to the slot wheel, one every \c period_slots slots. Used by add_reconf_ue().
  void add_ue_to_wheel(const ue_cell_configuration& ue_cfg, unsigned time_domain_offset, unsigned period_slots);

  // Sets the number of reserved CG HARQ processes on the UE cell HARQ entity. Used by add_reconf_ue().
  void update_harq_reservation(const ue_cell_configuration& ue_cfg) const;

  // Processes all CG PUSCH opportunities for the given slot.
  void allocate_slot_cg_opportunities(cell_slot_resource_allocator& slot_alloc);

  // Pre-reserves the CG PUSCH RBs and symbols in the UL resource grid for the given slot, for all the UEs with a CG
  // opportunity in that slot, before any dynamic PUSCH grants are allocated in it.
  void reserve_slot_cg_resources(cell_slot_resource_allocator& slot_alloc) const;

  // Pre-reserves the CG PUSCH resources over the whole resource grid for the UEs that were recently added or
  // reconfigured, and clears the list of updated UEs.
  void reserve_updated_ues_resources(cell_resource_allocator& res_alloc);

  // Pre-reserves the CG PUSCH RBs and symbols of a single UE in the UL resource grid for the given slot.
  void reserve_cg_resources(cell_slot_resource_allocator& slot_alloc, const ue_cell_configuration& ue_cfg) const;

  // Helper that runs preliminary checks on the CG opportunity validity.
  bool validate_cg_opportunity(const cell_slot_resource_allocator& slot_alloc, rnti_t rnti) const;

  // Allocates a single CG PUSCH opportunity for the given RNTI.
  bool allocate_cg_opportunity(cell_slot_resource_allocator& slot_alloc, rnti_t rnti);

  pusch_config_params build_cg_pusch_cfg_params(const ue_cell_configuration& ue_cell_cfg,
                                                uint8_t                      time_domain_allocation) const;

  void run_ues_activation(cell_slot_resource_allocator& pdcch_alloc);

  bool activate_ue(cell_slot_resource_allocator& pdcch_alloc, du_ue_index_t ue_index);

  void ues_resource_release(slot_point slot);

  // Undoes an activation attempt: returns the CG resource to the pool, removes the UE from the periodic wheel and
  // drops its grant info, leaving the UE in the pending list so that run_ues_activation() retries it.
  void release_ue_activation(ue_pending_activation& u);

  // Removes a UE's CG grant positions from the slot wheel. \c period_slots must be the same value that was passed to
  // add_ue_to_wheel(), otherwise stale entries are left behind; it is kept in ue_info for that purpose.
  void rem_ue_from_periodic_wheel(unsigned time_domain_offset, unsigned period_slots, rnti_t rnti);

  pdcch_ul_information* alloc_pdcch_ul_information(cell_slot_resource_allocator& pdcch_alloc, du_ue_index_t ue_idx);

  const cell_configuration& cell_cfg;
  uci_allocator&            uci_alloc;
  pdcch_resource_allocator& pdcch_sch;
  cg_type2_resource_manager res_mng;
  ue_repository&            ues;
  ocudulog::basic_logger&   logger;

  // Maximum CG periodicity in slots: sym5120x14 = 5120 slots (normal CP, 14 symbols/slot).
  static constexpr unsigned max_cg_slot_periodicity = 5120U;
  static constexpr unsigned max_expected_crc_delay  = 50;

  // Storage of the periodic CG PUSCH opportunities to be scheduled in the resource grid. Each position of the vector
  // represents a slot in a ring-like structure (i.e. slot % max_cg_slot_periodicity). Each of these vector
  // indexes/slots contains a list of RNTIs with a CG grant due in that slot.
  circular_vector<static_vector<rnti_t, MAX_PUSCH_PDUS_PER_SLOT>> periodic_pusch_slot_wheel;

  // UEs whose CG configuration has been added or updated in between the last and current slot indications. Their CG
  // resources still need to be pre-reserved over the whole resource grid.
  std::vector<rnti_t> updated_ues;

  std::vector<ue_pending_activation> ues_pending_activation;

  struct ue_info {
    units::bytes              tbs;
    uint8_t                   mcs;
    slot_point                activation_slot;
    cg_type2_resource::res_id resource_id;
    vrb_interval              vrbs;
    uint8_t                   time_domain_allocation;
    // CG period of this UE, in slots, as it was when the UE was activated. Drives both the stride used to fill and
    // unwind the periodic wheel and the activation timeout, so that a UE whose CG period differs from the cell-level
    // one is handled consistently.
    unsigned period_slots;
  };

  // TBS, in bytes, of the CG PUSCH grant of each UE, indexed by the UE's DU index. Insertion and removal do not
  // allocate memory.
  slotted_id_table<du_ue_index_t, ue_info, MAX_NOF_DU_UES> ues_grant_info;
};

} // namespace ocudu
