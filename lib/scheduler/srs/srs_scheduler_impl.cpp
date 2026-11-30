// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_scheduler_impl.h"
#include "../cell/resource_grid.h"
#include "srs_pdu_builder.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ran/srs/srs_bandwidth_configuration.h"
#include "ocudu/scheduler/sched_consts.h"

using namespace ocudu;

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

srs_scheduler_impl::srs_scheduler_impl(const cell_configuration& cell_cfg_, ue_cell_repository& ue_cell_db_) :
  cell_cfg(cell_cfg_), ue_cell_db(ue_cell_db_), logger(ocudulog::fetch_basic_logger("SCHED"))
{
  // Max size of the SRS resource slot wheel, dimensioned based on the maximum SRS periods.
  periodic_srs_slot_wheel.resize(static_cast<unsigned>(srs_periodicity::sl2560));

  // Pre-reserve space for the UEs that will be added.
  updated_ues.reserve(cell_cfg.max_nof_ue_contexts);
}

srs_scheduler_impl::~srs_scheduler_impl() = default;

/////////////////////          Public functions        ////////////////////////////

void srs_scheduler_impl::run_slot(cell_resource_allocator& cell_alloc)
{
  // Initial allocation: we allocate opportunities all over the grid.
  schedule_updated_ues_srs(cell_alloc);

  // Only allocate in the farthest slot in the grid. The allocation in the first slots of the grid has been completed by
  // the previous function.
  schedule_slot_srs(cell_alloc[cell_alloc.max_ul_slot_alloc_delay]);
}

void srs_scheduler_impl::stop()
{
  updated_ues.clear();
  for (auto& sl : periodic_srs_slot_wheel) {
    sl.clear();
  }
  pending_pos_requests.clear();
}

void srs_scheduler_impl::add_ue(const ue_cell_configuration& ue_cfg)
{
  add_ue_to_grid(ue_cfg, false);
}

void srs_scheduler_impl::add_ue_to_grid(const ue_cell_configuration& ue_cfg, bool is_reconf)
{
  const cell_srs_res_config* cell_srs = ue_cfg.cell_srs();
  const ue_srs_config*       ue_srs   = ue_cfg.srs();
  // This scheduler is only for periodic SRS resources.
  if (cell_srs == nullptr or ue_srs == nullptr or cell_srs->type != srs_type::periodic) {
    return;
  }

  add_resource(ue_cfg.crnti, cell_srs->period, ue_srs->offset, UE_SRS_RES_ID);

  // Register the UE in the list of recently configured UEs.
  // Note: We skip this step during RRC Reconfiguration because it would involve cancelling already scheduled SRSs
  // in the grid. While we don't fully support this feature, we leave the old SRSs in the grid. The worst that
  // can happen is some misdetected SRSs for a short period of time.
  if (not is_reconf) {
    updated_ues.push_back({ue_cfg.crnti, ue_update::type_t::new_ue});
  }
}

void srs_scheduler_impl::rem_ue(const ue_cell_configuration& ue_cfg)
{
  const cell_srs_res_config* cell_srs = ue_cfg.cell_srs();
  const ue_srs_config*       ue_srs   = ue_cfg.srs();
  if (cell_srs == nullptr or ue_srs == nullptr or cell_srs->type != srs_type::periodic) {
    return;
  }

  rem_resource(ue_cfg.crnti, cell_srs->period, ue_srs->offset, UE_SRS_RES_ID);
}

void srs_scheduler_impl::reconf_ue(const ue_cell_configuration& new_ue_cfg, const ue_cell_configuration& old_ue_cfg)
{
  const ue_srs_config* new_srs = new_ue_cfg.srs();
  const ue_srs_config* old_srs = old_ue_cfg.srs();
  if (new_srs != nullptr and old_srs != nullptr and *new_srs == *old_srs) {
    // Nothing changed.
    return;
  }

  rem_ue(old_ue_cfg);
  add_ue_to_grid(new_ue_cfg, true);
}

void srs_scheduler_impl::handle_positioning_measurement_request(
    const positioning_measurement_request::cell_info& cell_req)
{
  ocudu_assert(cell_req.cell_index == cell_cfg.cell_index,
               "Received positioning request for wrong cell: expected {}, got {}",
               cell_cfg.cell_index,
               cell_req.cell_index);

  // Ensure uniqueness of RNTI in the \c pending_pos_requests.
  if (std::any_of(pending_pos_requests.begin(),
                  pending_pos_requests.end(),
                  [&cell_req](const positioning_measurement_request::cell_info& prev_req) {
                    return prev_req.pos_rnti == cell_req.pos_rnti;
                  })) {
    // Avoid more than one positioning request per C-RNTI.
    logger.info("rnti={}: Positioning measurement request discarded. Cause: A previous request with the same RNTI is "
                "currently active",
                cell_req.pos_rnti);
    return;
  }

  if (cell_req.ue_index.has_value()) {
    // It is a positioning request for a connected UE.
    const ue_cell* ue_cc = ue_cell_db.find(cell_req.ue_index.value());
    if (ue_cc == nullptr) {
      logger.warning("ue={}: Positioning measurement request discarded. Cause: Non-existent UE",
                     cell_req.ue_index.value());
      return;
    }
    if (ue_cc->rnti() != cell_req.pos_rnti) {
      logger.warning("ue={}: Positioning measurement request discarded. Cause: Incorrect C-RNTI",
                     cell_req.ue_index.value());
      return;
    }
    ocudu_sanity_check(ue_cc->is_pcell(), "The SRS of a UE is only scheduled in its PCell");
    if (ue_cc->cfg().init_bwp().ul.ue_cfg() == nullptr) {
      logger.warning("ue={}: Positioning measurement request discarded. Cause: UE has no configured SRS config",
                     cell_req.ue_index.value());
      return;
    }

    // Register positioning request.
    updated_ues.push_back({cell_req.pos_rnti, ue_update::type_t::positioning_request});
    pending_pos_requests.push_back(cell_req);
  } else {
    // It is a positioning measurement for a UE of another cell.
    ocudu_assert(not is_crnti(cell_req.pos_rnti),
                 "UEs of neighbor cells should be represented by RNTIs in the reserved range");

    // Add SRS config to slot wheel.
    bool res_added = false;
    for (const auto& srs_res : cell_req.srs_to_measure.srs_res_list) {
      if (not srs_res.periodicity_and_offset.has_value()) {
        // Only periodic SRSs are handled at the moment.
        continue;
      }
      add_resource(cell_req.pos_rnti,
                   srs_res.periodicity_and_offset.value().period,
                   srs_res.periodicity_and_offset.value().offset,
                   srs_res.id.ue_res_id);
      res_added = true;
      logger.debug("rnti={}: neighbor cell UE's SRS for positioning added to SRS scheduler", cell_req.pos_rnti);
    }
    ocudu_assert(res_added, "Invalid positioning measurement request for rnti={}", cell_req.pos_rnti);

    // Register positioning request.
    pending_pos_requests.push_back(cell_req);
    updated_ues.push_back({cell_req.pos_rnti, ue_update::type_t::positioning_request});
  }

  return;
}

void srs_scheduler_impl::handle_positioning_measurement_stop(rnti_t pos_rnti)
{
  auto it = std::find_if(
      pending_pos_requests.begin(),
      pending_pos_requests.end(),
      [pos_rnti](const positioning_measurement_request::cell_info& prev_req) { return prev_req.pos_rnti == pos_rnti; });
  if (it == pending_pos_requests.end()) {
    logger.warning("rnti={}: Positioning measurement could not be stopped. Cause: No matching positioning procedure "
                   "for the same RNTI",
                   pos_rnti);
    return;
  }

  if (not it->ue_index.has_value()) {
    // Case of positioning for a neighbor cell UE.
    for (const auto& srs_res : it->srs_to_measure.srs_res_list) {
      rem_resource(it->pos_rnti,
                   srs_res.periodicity_and_offset.value().period,
                   srs_res.periodicity_and_offset.value().offset,
                   srs_res.id.ue_res_id);
    }
  }

  // Update allocated SRSs.
  updated_ues.push_back({pos_rnti, ue_update::type_t::positioning_stop});

  // Remove positioning request from pending list.
  pending_pos_requests.erase(it);
}

/////////////////////          Private functions        ////////////////////////////

void srs_scheduler_impl::schedule_slot_srs(ocudu::cell_slot_resource_allocator& slot_alloc)
{
  // For the provided slot, check if there are any pending SRS resources to allocate, and allocate them.
  auto& slot_srss = periodic_srs_slot_wheel[slot_alloc.slot.count() % periodic_srs_slot_wheel.size()];
  for (auto srs_info_it : slot_srss) {
    allocate_srs_opportunity(slot_alloc, srs_info_it);
  }
}

void srs_scheduler_impl::schedule_updated_ues_srs(cell_resource_allocator& cell_alloc)
{
  if (not updated_ues.empty()) {
    // Schedule SRS up to the farthest slot.
    for (unsigned n = 0; n != cell_alloc.max_ul_slot_alloc_delay; ++n) {
      cell_slot_resource_allocator& slot_alloc = cell_alloc[n];
      auto& slot_srss = periodic_srs_slot_wheel[(cell_alloc.slot_tx() + n).count() % periodic_srs_slot_wheel.size()];

      // Positioning was requested/stopped. Set positioning flag for already allocated PDUs in the grid.
      for (const ue_update& ue_upd : updated_ues) {
        if (ue_upd.type == ue_update::type_t::positioning_stop or
            ue_upd.type == ue_update::type_t::positioning_request) {
          for (auto& pdu : slot_alloc.result_builder().ul().srss()) {
            // Several positioning measurements can run at the same time, so only the PDUs of this RNTI change.
            if (pdu.crnti == ue_upd.rnti) {
              pdu.positioning_report_requested = ue_upd.type == ue_update::type_t::positioning_request;
            }
          }
        }
      }

      // Note: Allocations in slots closer than SCHEDULER_MAX_K2 are skipped, as UL grants for them may already have
      // been scheduled in a previous slot_indication call (PUSCH k2 can be as large as SCHEDULER_MAX_K2), before this
      // SRS resource existed. Allocating into them now would risk a resource collision with those already-committed
      // grants.
      if (n < SCHEDULER_MAX_K2) {
        continue;
      }

      // For all the periodic SRS info element at this slot, allocate only those that belong to the UE updated_ues.
      for (const periodic_srs_info& srs : slot_srss) {
        auto ue_it =
            std::find_if(updated_ues.begin(), updated_ues.end(), [&srs](const auto& u) { return u.rnti == srs.rnti; });
        if (ue_it == updated_ues.end()) {
          continue;
        }
        if (ue_it->type == ue_update::type_t::new_ue) {
          // New UE was created. Add SRS PDUs to the grid.
          allocate_srs_opportunity(slot_alloc, srs);
        } else if (ue_it->type == ue_update::type_t::positioning_request and not is_crnti(ue_it->rnti)) {
          // It is an SRS positioning request for a neighbor cell. Allocate SRS opportunities in the grid.
          allocate_srs_opportunity(slot_alloc, srs);
        }
      }
    }

    // Clear the list of updated UEs.
    updated_ues.clear();
  }
}

bool srs_scheduler_impl::allocate_srs_opportunity(cell_slot_resource_allocator& slot_alloc,
                                                  const periodic_srs_info&      srs_opportunity) const
{
  slot_point sl_srs = slot_alloc.slot;

  if (slot_alloc.result_builder().ul().srss().full()) {
    logger.warning("cell={} c-rnti={}: SRS resource id={} cannot be allocated for slot={}. Cause: SRS list is full",
                   cell_cfg.cell_index,
                   srs_opportunity.rnti,
                   fmt::underlying(srs_opportunity.srs_res_id),
                   sl_srs);
    return false;
  }

  // Check if there is a pending positioning request.
  const positioning_measurement_request::cell_info* pos_req = nullptr;
  for (const auto& pending_req : pending_pos_requests) {
    if (pending_req.pos_rnti == srs_opportunity.rnti) {
      pos_req = &pending_req;
      break;
    }
  }

  const bwp_configuration& ul_bwp_cfg = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params;

  // Fetch the SRS PDU, built from the SRS resource of the UE or from the positioning request.
  srs_info pdu;
  if (is_crnti(srs_opportunity.rnti)) {
    // SRS of UE connected to the cell.

    // Fetch UE cell.
    const ue_cell* ue_cc = get_ue_cell(srs_opportunity.rnti);
    if (ue_cc == nullptr) {
      logger.error("cell={} c-rnti={}: UE for which SRS is being scheduled was not found",
                   cell_cfg.cell_index,
                   srs_opportunity.rnti);
      return false;
    }

    if (not ue_cc->is_ul_enabled(sl_srs)) {
      logger.warning("cell={} c-rnti={}: slot={} for SRS resource id={} is being scheduled is not UL enabled",
                     cell_cfg.cell_index,
                     srs_opportunity.rnti,
                     sl_srs,
                     fmt::underlying(srs_opportunity.srs_res_id));
      return false;
    }

    const cell_srs_res_config* cell_srs = ue_cc->cfg().cell_srs();
    const ue_srs_config*       ue_srs   = ue_cc->cfg().srs();
    if (cell_srs == nullptr or ue_srs == nullptr) {
      logger.warning("cell={} c-rnti={}: SRS resource id={} cannot be allocated for slot={}. Cause: UE has no SRS "
                     "resource",
                     cell_cfg.cell_index,
                     srs_opportunity.rnti,
                     fmt::underlying(srs_opportunity.srs_res_id),
                     sl_srs);
      return false;
    }
    pdu = make_srs_pdu(srs_opportunity.rnti, ul_bwp_cfg, *cell_srs, *ue_srs, pos_req != nullptr);
  } else {
    // SRS for UE of neighbor cell.
    ocudu_assert(pos_req != nullptr, "Positioning SRS requested for invalid C-RNTI");
    const span<const srs_resource> srs_res_list = pos_req->srs_to_measure.srs_res_list;

    // Retrieve the SRS resource ID from the positioning request.
    const srs_resource* pos_srs_res =
        std::find_if(srs_res_list.begin(), srs_res_list.end(), [&srs_opportunity](const srs_resource& s) {
          return s.id.ue_res_id == srs_opportunity.srs_res_id;
        });
    if (pos_srs_res == srs_res_list.end()) {
      logger.warning("cell={} c-rnti={}: SRS resource id={} cannot be allocated for slot={}. Cause: SRS resource not "
                     "found in the positioning request",
                     cell_cfg.cell_index,
                     srs_opportunity.rnti,
                     fmt::underlying(srs_opportunity.srs_res_id),
                     sl_srs);
      return false;
    }
    pdu = make_srs_pdu(srs_opportunity.rnti, ul_bwp_cfg, *pos_srs_res, pos_req != nullptr);
  }

  // Fill only the RBs actually used by the SRS resource; this avoids the SRS symbols spuriously colliding with the
  // common PUCCH resources located at the edges of the UL BWP.
  // Note: We do not check for collisions because SRSs of multiple UEs can use the same RBs and symbols.
  const std::optional<srs_configuration> srs_bw_cfg = srs_configuration_get(pdu.config_index, pdu.bw_index);
  ocudu_assert(srs_bw_cfg.has_value(), "Invalid SRS bandwidth configuration");
  const crb_interval srs_crbs{pdu.freq_shift, pdu.freq_shift + srs_bw_cfg.value().m_srs};
  const grant_info   srs_grant{ul_bwp_cfg.scs, pdu.symbols, srs_crbs};
  slot_alloc.ul_res_grid.fill(srs_grant);

  // Add SRS PDU into results.
  [[maybe_unused]] const srs_info* pdu_ptr = slot_alloc.result_builder().ul().srss().emplace_back(pdu);
  ocudu_assert(pdu_ptr != nullptr, "c-rnti={}: Failed to allocate SRS PDU", srs_opportunity.rnti);

  return true;
}

void srs_scheduler_impl::add_resource(rnti_t crnti, srs_periodicity res_period, unsigned res_offset, srs_res_id res_id)
{
  // Add UE-SRS resource element for each offset in the periodic SRS slot wheel.
  auto srs_period = static_cast<unsigned>(res_period);
  // The wheel is indexed by DL slot, the SRS period/offset by UE UL slot.
  const unsigned wheel_start = cell_cfg.ue_ul_to_dl_slot_offset(res_offset, srs_period);
  for (unsigned wheel_offset = wheel_start, wheel_size = periodic_srs_slot_wheel.size(); wheel_offset < wheel_size;
       wheel_offset += srs_period) {
    auto& slot_wheel = periodic_srs_slot_wheel[wheel_offset];

    // Check if the UE is already in the slot wheel.
    auto* it = std::find_if(slot_wheel.begin(), slot_wheel.end(), [crnti, res_id](const auto& r) {
      return r.rnti == crnti and r.srs_res_id == res_id;
    });

    if (it == slot_wheel.end()) {
      // New UE-SRS resource: create a new element in the list of SRS opportunities.
      slot_wheel.push_back(periodic_srs_info{crnti, res_id});
    } else {
      logger.error("rnti={}: SRS resource id={} with period={} and offset={} already exists in the SRS slot wheel",
                   crnti,
                   fmt::underlying(res_id),
                   fmt::underlying(res_period),
                   res_offset);
    }
  }
}

void srs_scheduler_impl::rem_resource(rnti_t crnti, srs_periodicity res_period, unsigned res_offset, srs_res_id res_id)
{
  // For each offset in the periodic SRS slot wheel. The registration was shifted by k_mac in add_resource().
  auto           srs_period  = static_cast<unsigned>(res_period);
  const unsigned wheel_start = cell_cfg.ue_ul_to_dl_slot_offset(res_offset, srs_period);
  for (unsigned wheel_offset = wheel_start, wheel_size = periodic_srs_slot_wheel.size(); wheel_offset < wheel_size;
       wheel_offset += srs_period) {
    auto& slot_wheel = periodic_srs_slot_wheel[wheel_offset];

    // Check if the UE-SRS resource element is still in the slot wheel.
    auto* it = std::find_if(slot_wheel.begin(), slot_wheel.end(), [crnti, res_id](const auto& r) {
      return r.rnti == crnti and r.srs_res_id == res_id;
    });

    if (it != slot_wheel.end()) {
      // Move resource to last position and delete it to avoid O(N) removal.
      if (it != slot_wheel.end() - 1) {
        auto* last_it = slot_wheel.end() - 1;
        std::swap(*it, *last_it);
      }
      slot_wheel.pop_back();

    } else {
      logger.error(
          "rnti={}: no SRS resource id={} with period={} and offset={} found in the SRS slot wheel during UE removal",
          crnti,
          fmt::underlying(res_id),
          fmt::underlying(res_period),
          res_offset);
    }
  }
}

/////////////////////          Helper functions        ////////////////////////////

const ue_cell* srs_scheduler_impl::get_ue_cell(rnti_t rnti) const
{
  return ue_cell_db.find_by_rnti(rnti);
}
