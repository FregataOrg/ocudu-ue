// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../config/cell_configuration.h"
#include "../ue_context/ue_repository.h"
#include "configured_grant_scheduler.h"
#include "ocudu/adt/slotted_array.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ran/rnti.h"
#include "ocudu/scheduler/result/pdcch_info.h"

namespace ocudu {

struct cg_type2_resource {
  using res_id = unsigned;
  res_id       id;
  crb_interval crbs;
};

class cg_type2_resource_manager
{
public:
  explicit cg_type2_resource_manager(const cell_configuration& cell_cfg_);

  std::optional<cg_type2_resource> request_resource(slot_point cg_offset);

  void deallocate_resource(slot_point slot, cg_type2_resource::res_id res_id);

  /// Total number of CG resources currently free across all the slot offsets of the wheel.
  unsigned get_nof_free_resources() const;

private:
  const cell_configuration& cell_cfg;

  // Ring vector that keeps track of the RB usage (for CG, PRACH and PUCCH) at a given slot within the "CG period".
  // NOTE: more precisely, we use the LCM of CG period and PRACH period as length of the ring.
  circular_vector<crb_bitmap> cg_alloc_grid;
  // Ring vector that keeps track of how many RBs have been used for CG at a given slot within the "CG period".
  // NOTE: more precisely, we use the LCM of CG period and PRACH period as length of the ring.
  circular_vector<std::vector<cg_type2_resource::res_id>> free_resource_wheel;

  std::vector<cg_type2_resource> cg_resource_list;

  unsigned nof_free_resources;
};

} // namespace ocudu
