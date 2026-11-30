// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_resource_manager_periodic.h"
#include "srs_resource_generator.h"
#include "srs_resource_manager_helpers.h"
#include "ocudu/adt/format.h"
#include "ocudu/scheduler/config/pucch_guardbands.h"
#include "ocudu/scheduler/config/serving_cell_config_factory.h"

using namespace ocudu;

// Maximum number of SRS resources that can be generated in a cell.
// [Implementation-defined] We assume each UE has one and only one resource.
static constexpr unsigned MAX_NOF_CELL_SRS_RES = MAX_NOF_DU_UES;

static bool is_ul_slot(unsigned offset, const std::optional<tdd_ul_dl_config_common>& tdd_cfg)
{
  if (not tdd_cfg.has_value()) {
    return true;
  }
  const unsigned slot_index = offset % (NOF_SUBFRAMES_PER_FRAME * get_nof_slots_per_subframe(tdd_cfg.value().ref_scs));
  return has_active_tdd_ul_symbols(tdd_cfg.value(), slot_index);
}

static bool is_partially_ul_slot(unsigned offset, const std::optional<tdd_ul_dl_config_common>& tdd_cfg)
{
  if (not tdd_cfg.has_value()) {
    return false;
  }
  const unsigned slot_index = offset % (NOF_SUBFRAMES_PER_FRAME * get_nof_slots_per_subframe(tdd_cfg.value().ref_scs));
  return is_tdd_partial_ul_slot(tdd_cfg.value(), slot_index);
}

std::vector<cell_srs_resource>::const_iterator
srs_resource_manager_periodic::cell_context::get_cell_srs_res(unsigned cell_res_id)
{
  if (cell_res_id >= cell_srs_res_list.size()) {
    ocudu_assertion_failure("Cell resource ID out of range or invalid");
    return cell_srs_res_list.end();
  }
  return cell_srs_res_list.cbegin() + cell_res_id;
}

srs_resource_manager_periodic::cell_context::cell_context(const ran_cell_config& cfg) :
  cell_cfg(cfg), tdd_ul_dl_cfg_common(cfg.tdd_cfg)
{
  ocudu_assert(not cfg.init_bwp.srs_cfg.has_value() or cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::aperiodic,
               "Invalid SRS type");
}

void srs_resource_manager_periodic::add_cell(du_cell_index_t                           cell_idx,
                                             const ran_cell_config&                    cell_cfg,
                                             const std::optional<cell_srs_rrm_config>& cell_srs)
{
  ocudu_assert(not cells.contains(cell_idx), "Cell index={} already configured", cell_idx);

  cell_context cell_ctx(cell_cfg);

  ocudu_assert(not cell_ctx.cell_cfg.init_bwp.srs_cfg.has_value() or
                   cell_ctx.cell_cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::aperiodic,
               "Request to build aperiodic SRS configuration, but periodic parameters have been provided");

  if (not cell_ctx.cell_cfg.init_bwp.srs_cfg.has_value()) {
    cells.emplace(cell_idx, std::move(cell_ctx));
    return;
  }

  cell_ctx.cell_srs_res_list = cell_srs->res;

  const auto srs_period_slots = static_cast<unsigned>(cell_ctx.cell_cfg.init_bwp.srs_cfg->srs_period_prohib_time);
  // Reserve the size of the vector and set the SRS counter of each offset to 0.
  cell_ctx.slot_resource_cnt.reserve(srs_period_slots);
  cell_ctx.slot_resource_cnt.assign(srs_period_slots, 0U);
  cell_ctx.srs_res_offset_free_list.reserve(MAX_NOF_CELL_SRS_RES);
  cell_ctx.nof_res_per_symb_interval =
      static_cast<unsigned>(cell_ctx.cell_cfg.init_bwp.srs_cfg->tx_comb) *
      static_cast<unsigned>(cell_ctx.cell_cfg.init_bwp.srs_cfg->cyclic_shift_reuse_factor) *
      static_cast<unsigned>(cell_ctx.cell_cfg.init_bwp.srs_cfg->sequence_id_reuse_factor);

  for (unsigned offset = 0; offset != srs_period_slots; ++offset) {
    // We don't generate more than the maximum number of SRS resources per cell.
    if (cell_ctx.srs_res_offset_free_list.size() >= MAX_NOF_CELL_SRS_RES) {
      break;
    }

    // Verify whether the offset maps to a partially- or fully-UL slot.
    if (not is_ul_slot(offset, cell_ctx.tdd_ul_dl_cfg_common)) {
      continue;
    }

    for (unsigned cell_res_id = 0, e = cell_ctx.cell_srs_res_list.size(); cell_res_id != e; ++cell_res_id) {
      const cell_srs_resource& res = cell_ctx.cell_srs_res_list[cell_res_id];
      // Handle TDD and FDD configurations separately, as we treat partially-UL slots differently from
      // fully-UL slots.
      if (is_partially_ul_slot(offset, cell_ctx.tdd_ul_dl_cfg_common)) {
        // For partially-UL slots, we need to check if the SRS can be placed in the UL symbols of the slot.
        const auto&    tdd_cfg    = cell_ctx.tdd_ul_dl_cfg_common.value();
        const unsigned slot_index = offset % (NOF_SUBFRAMES_PER_FRAME * get_nof_slots_per_subframe(tdd_cfg.ref_scs));
        const ofdm_symbol_range srs_symbols = srs_res_mng_details::get_srs_symbols_in_partial_ul_slot(
            get_active_tdd_ul_symbols(tdd_cfg, slot_index, cyclic_prefix::NORMAL),
            cell_ctx.cell_cfg.init_bwp.srs_cfg->nof_symbols);
        if (not srs_symbols.contains(res.symbols)) {
          continue;
        }
      }
      // NOTE: for TDD, the offset that are not UL slots are skipped above.
      // FDD case and TDD case for fully-UL slot.
      else if (res.symbols.start() <
               NOF_OFDM_SYM_PER_SLOT_NORMAL_CP - cell_ctx.cell_cfg.init_bwp.srs_cfg->max_nof_symbols.value()) {
        continue;
      }
      cell_ctx.srs_res_offset_free_list.emplace_back(cell_res_id, offset);
    }
  }

  cells.emplace(cell_idx, std::move(cell_ctx));
}

bool srs_resource_manager_periodic::alloc_resources(ue_cell_config& ue_cell_cfg)
{
  auto& ue_du_cell = cells[ue_cell_cfg.serv_cell_cfg.cell_index];

  ocudu_assert(not ue_cell_cfg.rrm.srs.has_value(), "The UE already has an SRS resource");

  // If SRS is not enabled on this cell, don't allocate anything.
  if (not ue_du_cell.cell_cfg.init_bwp.srs_cfg.has_value()) {
    return true;
  }

  auto& free_srs_list = ue_du_cell.srs_res_offset_free_list;
  // Verify whether there are SRS resources to allocate a new UE.
  if (free_srs_list.empty()) {
    return false;
  }

  // Find the best resource ID and offset for this UE, according to the class policy.
  auto srs_res_id_offset = ue_du_cell.find_optimal_ue_srs_resource();
  ocudu_assert(srs_res_id_offset != free_srs_list.end(), "No SRS resource returned from a non-emtpy set");

  const unsigned srs_offset = srs_res_id_offset->second;
  ocudu_assert(ue_du_cell.cell_cfg.ul_carrier.nof_ant == 1 or ue_du_cell.cell_cfg.ul_carrier.nof_ant == 2 or
                   ue_du_cell.cell_cfg.ul_carrier.nof_ant == 4 or ue_du_cell.cell_cfg.ul_carrier.nof_ant == 8,
               "The number of UL antenna ports is not valid");
  ue_cell_cfg.rrm.srs = ue_srs_rrm_config{.cell_res_id = static_cast<uint16_t>(srs_res_id_offset->first),
                                          .offset      = static_cast<uint16_t>(srs_offset)};

  // Remove the allocated SRS resource from the free list.
  free_srs_list.erase(srs_res_id_offset);

  // Update the SRS resource per slot counter.
  ++ue_du_cell.slot_resource_cnt[srs_offset];

  return true;
}

std::vector<srs_resource_manager_periodic::cell_context::pair_res_id_offset>::const_iterator
srs_resource_manager_periodic::cell_context::find_optimal_ue_srs_resource()
{
  // The weights assigned here can be set to arbitrarily value, as long as:
  // - symbol_weight_base is greater than 0;
  // - reuse_slot_discount is less than symbol_weight_base;
  // - max_weight > symbol_weight_base * (srs_builder_params::max_nof_symbols / srs_builder_params::nof_symbols).
  static constexpr unsigned max_weight         = 100U;
  static constexpr unsigned symbol_weight_base = 10U;
  // We give a discount to the symbol weight if the offset is already used but not full.
  static constexpr unsigned partial_symb_interval_discount = symbol_weight_base / 2U;

  const auto weight_function = [&](const pair_res_id_offset& srs_res) {
    if (cell_cfg.tdd_cfg.has_value() and is_partially_ul_slot(srs_res.second, cell_cfg.tdd_cfg)) {
      return 0U;
    }

    // SRS res config.
    const auto srs_res_cfg_it = get_cell_srs_res(srs_res.first);

    if (srs_res_cfg_it == cell_srs_res_list.end()) {
      return max_weight;
    }

    // Give priority to the last symbol intervals within a slot. This reduces the space used for the SRS in a slot.
    const unsigned symb_weight =
        symbol_weight_base *
        ((NOF_OFDM_SYM_PER_SLOT_NORMAL_CP - srs_res_cfg_it->symbols.start()) / srs_res_cfg_it->symbols.length());

    // We consider a discount if the offset is already used but not full; this way, we give an incentive
    // to the SRS resources not to be allocated on a new slot, to avoid taking PUSCH symbols on a new
    // slot.
    const unsigned reuse_slot_discount =
        offset_interval_used_not_full(srs_res.second) ? partial_symb_interval_discount : 0U;

    return symb_weight - reuse_slot_discount;
  };

  auto optimal_res_it =
      std::min_element(srs_res_offset_free_list.begin(),
                       srs_res_offset_free_list.end(),
                       [&weight_function](const pair_res_id_offset& lhs, const pair_res_id_offset& rhs) {
                         return weight_function(lhs) < weight_function(rhs);
                       });

  return optimal_res_it;
}

void srs_resource_manager_periodic::dealloc_resources(const ue_cell_config& ue_cell_cfg)
{
  const auto& cell_cfg_ded = ue_cell_cfg.serv_cell_cfg;
  // This is the cell index inside the DU.
  auto& ue_du_cell = cells[cell_cfg_ded.cell_index];

  ocudu_assert(not ue_du_cell.cell_cfg.init_bwp.srs_cfg.has_value() or
                   ue_du_cell.cell_cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::aperiodic,
               "This function is not compatible with aperiodic SRS");

  if (not ue_du_cell.cell_cfg.init_bwp.srs_cfg.has_value() or
      ue_du_cell.cell_cfg.init_bwp.srs_cfg->srs_type_enabled != srs_type::periodic) {
    return;
  }

  ocudu_assert(ue_cell_cfg.rrm.srs.has_value(), "The UE has no SRS resource to deallocate");
  const ue_srs_rrm_config& ue_srs = *ue_cell_cfg.rrm.srs;

  ue_du_cell.srs_res_offset_free_list.emplace_back(ue_srs.cell_res_id, ue_srs.offset);

  // Update the used_not_full slot vector.
  ocudu_assert(ue_du_cell.slot_resource_cnt[ue_srs.offset] != 0,
               "The slot resource counter is expected to be non-zero");
  --ue_du_cell.slot_resource_cnt[ue_srs.offset];
}
