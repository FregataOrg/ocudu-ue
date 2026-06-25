// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ntn_orbital_compute_module.h"
#include "ocudu/adt/span.h"
#include "ocudu/ntn/ntn_configuration_manager_config.h"
#include "ocudu/ran/sib/system_info_config.h"
#include "ocudu/ran/slot_point.h"

namespace ocudu {
namespace ocudu_ntn {

/// Assembles SIB19 broadcast content from orbital computation results and cell configuration.
class ntn_assistance_info_generator
{
public:
  /// \brief Assembles sib19_info from OCM results and cell configuration.
  ///
  /// \param cell_cfg      Per-cell NTN configuration.
  /// \param epoch_slot    SIB19 epoch Tx slot (used to populate ntn_cfg epoch_time sfn/subframe).
  /// \param serving_reply OCM result for the serving satellite.
  /// \param sat_sw_reply  OCM result for the sat-switch target satellite, or nullptr if not applicable.
  /// \param ncell_replies OCM results for each neighbor cell, indexed to match cell_cfg.ncells.
  /// \return Assembled sib19_info.
  static sib19_info generate_sib19_info(const ntn_cell_config&        cell_cfg,
                                        slot_point                    epoch_slot,
                                        const ntn_orbital_state&      serving_reply,
                                        const ntn_orbital_state*      sat_sw_reply,
                                        span<const ntn_orbital_state> ncell_replies);
};

} // namespace ocudu_ntn
} // namespace ocudu
