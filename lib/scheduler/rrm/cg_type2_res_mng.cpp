// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/scheduler/rrm/cg_type2_res_mng.h"
#include "ocudu/adt/format.h"
#include "ocudu/scheduler/config/ran_cell_config_helper.h"
#include "ocudu/scheduler/scheduler_configurator.h"

using namespace ocudu;

cg_type2_res_mng::cell_context::cell_context(const ran_cell_config& cell_cfg_) :
  default_cg_config(config_helpers::make_default_cell_cg_config(cell_cfg_))
{
}

void cg_type2_res_mng::add_cell(du_cell_index_t cell_idx, const ran_cell_config& cell_cfg)
{
  // NOTE: the consistency of the CG parameters (i.e. that the number of RBs required per UE does not exceed the
  // maximum number of RBs reserved for CG in the cell) is enforced by the scheduler cell configuration validator.
  cells.emplace(cell_idx, cell_cfg);
}

void cg_type2_res_mng::rem_cell(du_cell_index_t cell_idx)
{
  cells.erase(cell_idx);
}

// The logic of this class to assign the CG resources is to fist select the offset with the minimum number of RBs used
// for CG. Once the offset is chosen, the class allocates a set of contiguous RBs to the UE.
bool cg_type2_res_mng::alloc_resources(ue_cell_config& ue_cell_cfg)
{
  // Skip cells without CG configured (not registered in the CG resource manager).
  if (not cells.contains(ue_cell_cfg.serv_cell_cfg.cell_index)) {
    return true;
  }

  auto& cell = cells[ue_cell_cfg.serv_cell_cfg.cell_index];

  // Build the full CG configuration from the cell-level defaults. This populates all fields of cg_configuration,
  // including rrc_configured_ul_grant_cfg, from the cg_builder_params stored in the cell config.
  cg_configuration ue_cg_cfg = cell.default_cg_config;

  // NOTE: CS-RNTI is allocated by the MAC layer's RNTI manager during UE reconfiguration and stored back via
  // set_cs_rnti().

  ocudu_assert(not ue_cg_cfg.rrc_configured_ul_grant_cfg.has_value(),
               "rrc_configured_ul_grant must not be set for a Type 2 CG");

  // > Common parameters: fill serving_cell_cfg with the full CG configuration.
  ue_cell_cfg.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.emplace(ue_cg_cfg);

  return true;
}

void cg_type2_res_mng::dealloc_resources(ue_cell_config& ue_cell_cfg)
{
  if (not cells.contains(ue_cell_cfg.serv_cell_cfg.cell_index)) {
    return;
  }
  if (not ue_cell_cfg.serv_cell_cfg.ul_config.has_value() or
      not ue_cell_cfg.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.has_value()) {
    return;
  }

  // Reset the CG configuration.
  ue_cell_cfg.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.reset();
}
