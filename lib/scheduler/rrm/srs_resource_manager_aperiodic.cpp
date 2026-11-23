// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_resource_manager_aperiodic.h"
#include "ocudu/adt/format.h"
#include "ocudu/scheduler/config/serving_cell_config_factory.h"

using namespace ocudu;

void srs_resource_manager_aperiodic::add_cell(du_cell_index_t cell_idx,
                                              const ran_cell_config& /* cell_cfg */,
                                              const std::optional<cell_srs_rrm_config>& cell_srs)
{
  ocudu_assert(not cells.contains(cell_idx), "Cell index={} already configured", cell_idx);
  ocudu_assert(not cell_srs.has_value() or cell_srs->type == srs_type::aperiodic,
               "Request to build aperiodic SRS configuration, but periodic parameters have been provided");

  cell_context cell_ctx;
  // Set the SRS counter of each resource to 0.
  cell_ctx.srs_res_usage.assign(cell_srs.has_value() ? cell_srs->res.size() : 0U, 0U);

  cells.emplace(cell_idx, std::move(cell_ctx));
}

bool srs_resource_manager_aperiodic::alloc_resources(ue_cell_config& ue_cell_cfg)
{
  auto& ue_du_cell = cells[ue_cell_cfg.serv_cell_cfg.cell_index];

  ocudu_assert(not ue_cell_cfg.rrm.srs.has_value(), "The UE already has an SRS resource");

  // Find the best resource ID this UE, according to the class policy.
  const auto opt_srs_res_it = std::min_element(ue_du_cell.srs_res_usage.begin(),
                                               ue_du_cell.srs_res_usage.end(),
                                               [](const unsigned lhs, const unsigned rhs) { return lhs < rhs; });
  ocudu_assert(opt_srs_res_it != ue_du_cell.srs_res_usage.end(), "No SRS resource returned from a non-emtpy set");

  const auto opt_res_idx = std::distance(ue_du_cell.srs_res_usage.begin(), opt_srs_res_it);

  ue_cell_cfg.rrm.srs = ue_srs_rrm_config{.cell_res_id = static_cast<uint16_t>(opt_res_idx)};

  // Update the counter of UEs using this resource.
  ++ue_du_cell.srs_res_usage[opt_res_idx];

  return true;
}

void srs_resource_manager_aperiodic::dealloc_resources(const ue_cell_config& ue_cell_cfg)
{
  // This is the cell index inside the DU.
  auto& ue_du_cell = cells[ue_cell_cfg.serv_cell_cfg.cell_index];

  ocudu_assert(ue_cell_cfg.rrm.srs.has_value(), "The UE has no SRS resource to deallocate");
  const unsigned res_id_to_deallocate = ue_cell_cfg.rrm.srs->cell_res_id;

  ocudu_assert(res_id_to_deallocate < ue_du_cell.srs_res_usage.size(),
               "The slot resource counter is expected to be non-zero");
  // Update the used_not_full slot vector.
  ocudu_assert(ue_du_cell.srs_res_usage[res_id_to_deallocate] != 0,
               "The slot resource counter is expected to be non-zero");
  --ue_du_cell.srs_res_usage[res_id_to_deallocate];
}
