// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cg_type2_resource_manager.h"
#include "ocudu/adt/format.h"
#include "ocudu/ran/resource_allocation/resource_allocation_frequency.h"
#include "ocudu/scheduler/config/ran_cell_config_helper.h"
#include "ocudu/scheduler/rrm/cg_res_mng.h"
#include "ocudu/scheduler/scheduler_configurator.h"
#include "ocudu/scheduler/support/rb_helper.h"

using namespace ocudu;

cg_type2_resource_manager::cg_type2_resource_manager(const cell_configuration& cell_cfg_) : cell_cfg(cell_cfg_)
{
  // Compute the CRB block of each CG resource. Each resource takes the next block of CRBs, so that two UEs activated
  // on the same slot offset, which are necessarily handed two different resource ids, never end up transmitting on the
  // same RBs.
  const std::vector<crb_interval> cg_res_crbs = config_helpers::compute_cg_type2_freq_resources(cell_cfg.params);
  cg_resource_list.reserve(cg_res_crbs.size());
  for (unsigned n = 0, sz = cg_res_crbs.size(); n != sz; ++n) {
    cg_resource_list.push_back({n, cg_res_crbs[n]});
  }

  // Resize the free resource wheel according to the CG period in slot.
  ocudu_assert(cell_cfg.params.init_bwp.cg_cfg.has_value() and
                   cell_cfg.params.init_bwp.cg_cfg.value().periodicity.has_value(),
               "Configured Grant must be configured and with a period set");
  free_resource_wheel.resize(static_cast<unsigned>(cell_cfg.params.init_bwp.cg_cfg.value().periodicity.value()));

  // Add the resources to the wheel, at the slot offsets that are usable for CG.
  reset();
}

void cg_type2_resource_manager::reset()
{
  for (std::vector<cg_type2_resource::res_id>& free_res_at_offset : free_resource_wheel) {
    free_res_at_offset.clear();
  }

  nof_free_resources = 0;
  for (unsigned offset : config_helpers::compute_cg_usable_slot_offsets(cell_cfg.params)) {
    free_resource_wheel[offset].reserve(cg_resource_list.size());
    for (const auto& cg_res : cg_resource_list) {
      // TODO: optimize allocation so that the first resource is the closest to the PUCCH guardband.
      free_resource_wheel[offset].push_back(cg_res.id);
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
