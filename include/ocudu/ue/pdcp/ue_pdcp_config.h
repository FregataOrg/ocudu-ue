// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/pdcp/pdcp_config.h"
#include "ocudu/pdcp/pdcp_entity.h"
#include "ocudu/ran/rb_id.h"
#include "ocudu/support/timers.h"
#include <cstdint>
#include <memory>

namespace ocudu::oue {

/// Creates the default UE SRB PDCP configuration.
pdcp_config make_ue_srb_pdcp_config();

/// Creates a UE DRB PDCP configuration with the same SN size in both directions.
/// Leaves header compression unset. The shared RX constructor checks for invalid profiles only when uplink-only ROHC
/// is configured and logs an error if any profile other than 0x0006 is enabled.
pdcp_config make_ue_drb_pdcp_config(pdcp_sn_size       sn_size,
                                    pdcp_rlc_mode      rlc_mode,
                                    pdcp_discard_timer discard_timer,
                                    pdcp_t_reordering  t_reordering,
                                    bool               integrity_required,
                                    bool               ciphering_required);

/// UE PDCP bearer configuration and dependencies.
struct ue_pdcp_entity_creation_message {
  rb_id_t                         rb_id;
  pdcp_config                     config;
  pdcp_tx_lower_notifier&         tx_lower;
  pdcp_tx_upper_control_notifier& tx_upper_cn;
  pdcp_rx_upper_data_notifier&    rx_upper_dn;
  pdcp_rx_upper_control_notifier& rx_upper_cn;
  timer_factory                   ctrl_timer_factory;
  task_executor&                  ctrl_executor;
  task_executor&                  ul_executor;
  task_executor&                  dl_executor;
  task_executor&                  crypto_executor;
  uint32_t                        max_nof_crypto_workers = 1;
};

/// Creates a UE PDCP entity. The notifiers, timer manager and executors must outlive the entity.
std::unique_ptr<pdcp_entity> create_ue_pdcp_entity(const ue_pdcp_entity_creation_message& msg);

} // namespace ocudu::oue
