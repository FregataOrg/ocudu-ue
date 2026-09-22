// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cg_type2_resource_manager.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/prach/prach_time_mapping.h"
#include "ocudu/ran/resource_allocation/resource_allocation_frequency.h"
#include "ocudu/scheduler/config/pucch_guardbands.h"
#include "ocudu/scheduler/config/pucch_resource_generator.h"
#include "ocudu/scheduler/config/ran_cell_config_helper.h"
#include "ocudu/scheduler/rrm/cg_res_mng.h"
#include "ocudu/scheduler/scheduler_configurator.h"
#include "ocudu/scheduler/support/rb_helper.h"

using namespace ocudu;

cg_type2_resource_manager::cg_type2_resource_manager(const cell_configuration& cell_cfg_) : cell_cfg(cell_cfg_)
{
  // Get PUCCH guardbands.
  ocudu_assert(cell_cfg.params.ul_cfg_common.init_ul_bwp.pucch_cfg_common.has_value(),
               "PUCCH Config Common not configured");
  const std::vector<pucch_resource> cell_pucch_res_list = config_helpers::generate_cell_pucch_res_list(
      cell_cfg.params.init_bwp.pucch.resources, cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params.crbs.length());
  crb_bitmap pucch_crbs =
      compute_pucch_crbs(cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params.crbs,
                         cell_cfg.params.ul_cfg_common.init_ul_bwp.pucch_cfg_common.value().pucch_resource_common,
                         cell_pucch_res_list);
  const unsigned nof_non_pucch_crbs =
      cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params.crbs.length() - pucch_crbs.count();

  // Calculate RBs per CG resource and number of CG resources per slot.
  const cg_configuration default_cg_config(config_helpers::make_default_cell_cg_config(cell_cfg.params));
  const unsigned nof_cg_rbs_per_ue = config_helpers::compute_nof_cg_prbs_per_ue(cell_cfg.params, default_cg_config);
  const unsigned nof_cg_res_per_slot =
      std::min(cell_cfg.params.init_bwp.cg_cfg->max_nof_cell_cg_rbs, nof_non_pucch_crbs) / nof_cg_rbs_per_ue;

  cg_resource_list.reserve(nof_cg_res_per_slot);
  // Only considers the lower part of the spectrum, as we allocate CG resources on that side
  unsigned cg_crb_start = pucch_crbs.find_highest(0, pucch_crbs.size() / 2, true) + 1;
  for (unsigned n = 0; n != nof_cg_res_per_slot; ++n) {
    // Each resource takes the next block of CRBs, so that two UEs activated on the same slot offset, which are
    // necessarily handed two different resource ids, never end up transmitting on the same RBs.
    cg_resource_list.push_back({n, {cg_crb_start, cg_crb_start + nof_cg_rbs_per_ue}});
    cg_crb_start += nof_cg_rbs_per_ue;
  }

  // Computes PRACH periodicity, slot and LCM of CG period and PRACH period.
  const auto                                ul_scs = cell_cfg.params.ul_cfg_common.init_ul_bwp.generic_params.scs;
  const prach_helper::preamble_slot_mapping td_mapper(
      cell_cfg.params.dl_carrier.band,
      ul_scs,
      cell_cfg.params.ul_cfg_common.init_ul_bwp.rach_cfg_common.value().rach_cfg_generic.prach_config_index);

  const unsigned prach_period_sl =
      get_nof_slots_per_subframe(ul_scs) * static_cast<unsigned>(NOF_SUBFRAMES_PER_FRAME) * td_mapper.sfn_period();
  ocudu_assert(prach_period_sl > 0, "PRACH opportunities period must be positive");

  ocudu_assert(cell_cfg.params.init_bwp.cg_cfg.has_value() and
                   cell_cfg.params.init_bwp.cg_cfg.value().periodicity.has_value(),
               "Configured Grant must be configured and with a period set");
  const auto cg_period_sl = static_cast<unsigned>(cell_cfg.params.init_bwp.cg_cfg.value().periodicity.value());

  const unsigned prach_cg_period_lcm = std::lcm(prach_period_sl, cg_period_sl);

  auto cg_slot_collide_with_prach = [&](unsigned n) {
    for (; n < prach_cg_period_lcm; n += cg_period_sl) {
      if (td_mapper.has_prach_occasion(slot_point(ul_scs, n % prach_period_sl))) {
        return true;
      }
    }
    return false;
  };

  // Resize the free resource wheel according to the CG period in slot.
  free_resource_wheel.resize(cg_period_sl);

  nof_free_resources = 0;
  for (unsigned n = 0; n != cg_period_sl; ++n) {
    // Not an UL slot, skip.
    if (cell_cfg.is_tdd() and not is_tdd_full_ul_slot(cell_cfg.params.tdd_cfg.value(),
                                                      n % nof_slots_per_tdd_period(cell_cfg.params.tdd_cfg.value()))) {
      continue;
    }

    // Slot collides with PRACH, skip.
    if (cg_slot_collide_with_prach(n)) {
      continue;
    }

    // Add resources to the wheel.
    free_resource_wheel[n].reserve(nof_cg_res_per_slot);
    for (const auto& cg_res : cg_resource_list) {
      // TODO: optimize allocation so that the first resource is the closest to the PUCCH guardband.
      free_resource_wheel[n].push_back(cg_res.id);
      ++nof_free_resources;
    }
  }
}

std::optional<cg_type2_resource> cg_type2_resource_manager::request_resource(unsigned cg_offset)
{
  auto& free_resources_at_cg_offset = free_resource_wheel[cg_offset];
  if (free_resources_at_cg_offset.empty()) {
    return std::nullopt;
  }

  const cg_type2_resource::res_id res_id_to_allocate = free_resources_at_cg_offset.back();
  free_resources_at_cg_offset.pop_back();

  // Resources are stored in order of ID.
  ocudu_assert(nof_free_resources != 0, "Unexpected nof of free CG type2 resources");
  --nof_free_resources;
  return cg_resource_list[res_id_to_allocate];
}

unsigned cg_type2_resource_manager::get_nof_free_resources() const
{
  return nof_free_resources;
}

void cg_type2_resource_manager::deallocate_resource(unsigned cg_offset, cg_type2_resource::res_id res_id)
{
  auto& free_resources_at_cg_offset = free_resource_wheel[cg_offset];
  ocudu_assert(std::find(free_resources_at_cg_offset.begin(), free_resources_at_cg_offset.end(), res_id) ==
                   free_resources_at_cg_offset.end(),
               "Resource id={} to deallocate already present in the wheel at CG time offset={}",
               res_id,
               cg_offset);

  ++nof_free_resources;
  free_resources_at_cg_offset.push_back(res_id);
}
