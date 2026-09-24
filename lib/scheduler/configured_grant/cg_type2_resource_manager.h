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

  std::optional<cg_type2_resource> request_resource(unsigned cg_offset);

  void deallocate_resource(unsigned cg_offset, cg_type2_resource::res_id res_id);

  /// Total number of CG resources currently free across all the slot offsets of the wheel.
  unsigned get_nof_free_resources() const;

  /// \brief Returns every CG resource to the pool, discarding all outstanding allocations.
  ///
  /// Called on cell deactivation: the UEs holding a CG resource are dropped straight from the UE repository, without
  /// going through configured_grant_scheduler::rem_ue(), so this is the only point at which their resources can be
  /// reclaimed.
  void reset();

private:
  const cell_configuration& cell_cfg;
  // Ring vector that keeps track of how many RBs have been used for CG at a given slot within the "CG period".
  // NOTE: more precisely, we use the LCM of CG period and PRACH period as length of the ring.
  circular_vector<std::vector<cg_type2_resource::res_id>> free_resource_wheel;

  std::vector<cg_type2_resource> cg_resource_list;

  unsigned nof_free_resources;
};

} // namespace ocudu
