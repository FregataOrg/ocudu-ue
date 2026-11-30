// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/slotted_array.h"
#include "ocudu/scheduler/config/ran_cell_config.h"
#include "ocudu/scheduler/config/serving_cell_config.h"
#include "ocudu/scheduler/rrm/cell_rrm_config.h"
#include "ocudu/scheduler/rrm/srs_resource_manager.h"

namespace ocudu {

class srs_resource_manager_aperiodic : public srs_resource_manager
{
public:
  void add_cell(du_cell_index_t                           cell_idx,
                const ran_cell_config&                    cell_cfg,
                const std::optional<cell_srs_rrm_config>& cell_srs) override;

  /// The SRS resources are allocate according to the following policy:
  /// - Allocate an SRS resource that has not been allocated to any UE.
  /// - If all SRS resources have been allocated to at least a UE, allocates the one that has been assigned to the
  /// smaller number of UEs.
  bool alloc_resources(ue_cell_config& ue_cell_cfg) override;

  void dealloc_resources(const ue_cell_config& ue_cell_cfg) override;

  unsigned get_nof_srs_free_res_offsets(du_cell_index_t cell_idx) const override
  {
    // Return max value, as there is no hard limitation in case of aperiodic SRS.
    return cell_context::max_nof_srs_res;
  }

private:
  struct cell_context {
    // Maximum number of SRS resources that can be generated in a cell.
    // [Implementation-defined] We assume each UE has one and only one resource.
    static constexpr unsigned max_nof_srs_res = MAX_NOF_DU_UES;
    // Keeps the count (i.e, \ref srs_res_usage[cell_res_id]) of how many UEs have been assigned the resource ID
    // \ref cell_res_id.
    std::vector<unsigned> srs_res_usage;
  };

  // Contains the resources for the different cells of the DU.
  slotted_id_table<du_cell_index_t, cell_context, MAX_NOF_DU_CELLS> cells;
};

} // namespace ocudu
