// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../include/ocudu/scheduler/rrm/cg_resource_manager_factory.h"
#include "ocudu/scheduler/config/ran_cell_config.h"
#include "ocudu/scheduler/rrm/cg_res_mng.h"
#include "ocudu/scheduler/rrm/cg_resource_manager.h"
#include "ocudu/scheduler/rrm/cg_type2_res_mng.h"

using namespace ocudu;

std::unique_ptr<cg_resource_manager> ocudu::create_cg_resource_manager(const ran_cell_config& first_cell_cfg)
{
  if (first_cell_cfg.init_bwp.cg_cfg.has_value() and first_cell_cfg.init_bwp.cg_cfg.value().type2) {
    return std::make_unique<cg_type2_res_mng>();
  }
  return std::make_unique<cg_type1_res_mng>();
}
