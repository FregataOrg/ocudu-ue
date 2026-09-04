// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/configured_grant/cg_configuration.h"
#include "ocudu/ran/resource_allocation/rb_interval.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/support/units.h"
#include <optional>

namespace ocudu {

/// Class that keeps track of CG state variables: motivated by CG type 2, in which TBS, MCS, VRBs and slot offset and TD
/// allocation can potentially change during the scheduling life. The class provides an API that can be used for both CG
/// type 1 and type 2
class ue_conf_grant_state_manager
{
public:
  /// Updates CG configuration.
  void reconfigure(const cg_configuration* cg_cfg_)
  {
    cg_cfg = cg_cfg_;

    if (cg_cfg == nullptr) {
      return;
    }

    period_slots = static_cast<unsigned>(cg_cfg->periodicity);

    // Reset CG state.
    update_state(units::bytes{0U}, {0U, 0U}, 0U, 0U, std::variant<unsigned, slot_point>{slot_point{}});
  }

  /// Test whether this is a slot with CG opportunity.
  bool is_cg_slot(slot_point slot) const
  {
    if (cg_cfg == nullptr) {
      return false;
    }

    if (std::holds_alternative<unsigned>(activation_slot)) {
      ocudu_assert(cg_cfg->rrc_configured_ul_grant_cfg.has_value(), "Incomplete configuration for CG type1 ");
      if (slot.count() % static_cast<unsigned>(cg_cfg->periodicity) ==
          cg_cfg->rrc_configured_ul_grant_cfg.value().time_domain_offset) {
        return true;
      }
    } else {
      if (not std::get<slot_point>(activation_slot).valid()) {
        return false;
      }
      if ((slot - std::get<slot_point>(activation_slot)) % static_cast<unsigned>(cg_cfg->periodicity) == 0) {
        return true;
      }
    }

    return false;
  }

  /// Update CG state variables.
  void update_state(units::bytes                       tbs_,
                    vrb_interval                       vrbs_,
                    uint8_t                            mcs_,
                    uint8_t                            td_alloc,
                    std::variant<unsigned, slot_point> activation_slot_)
  {
    tbs                    = tbs_;
    vrbs                   = vrbs_;
    time_domain_allocation = td_alloc;
    mcs                    = mcs_;
    activation_slot        = activation_slot_;
  }

  /// Getters for state variables.
  units::bytes                       get_tbs() const { return cg_cfg != nullptr ? tbs : units::bytes{0U}; }
  uint8_t                            get_mcs() const { return cg_cfg != nullptr ? mcs : uint8_t{0U}; }
  std::variant<unsigned, slot_point> get_activation_slot() const { return activation_slot; }
  unsigned                           get_period_slots() const { return cg_cfg != nullptr ? period_slots : 0U; }
  vrb_interval                       get_vrbs() const { return cg_cfg != nullptr ? vrbs : vrb_interval{0U, 0U}; }

private:
  const cg_configuration* cg_cfg;

  // Values that only depend on the CG configuration only.
  unsigned period_slots;

  // Values that are subject to change during scheduling life.
  units::bytes                       tbs;
  std::variant<unsigned, slot_point> activation_slot;
  uint8_t                            mcs;
  vrb_interval                       vrbs;
  uint8_t                            time_domain_allocation;
};

} // namespace ocudu
