// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/rlc/rlc_config.h"
#include "ocudu/rlc/rlc_entity.h"
#include "ocudu/rlc/rlc_window_seg_pools.h"
#include <memory>

namespace ocudu {
class byte_buffer_recycler;
class rlc_pcap;
class task_executor;
class timer_manager;
} // namespace ocudu

namespace ocudu::oue {

/// \brief Configuration and dependencies for a UE RLC bearer.
///
/// The notifiers, timers and executors are required. All supplied dependencies must outlive the entity.
struct ue_rlc_entity_creation_message {
  rb_id_t                              rb_id;
  rlc_config                           config;
  rlc_rx_upper_layer_data_notifier*    rx_upper_dn;
  rlc_tx_upper_layer_data_notifier*    tx_upper_dn;
  rlc_tx_upper_layer_control_notifier* tx_upper_cn;
  rlc_tx_lower_layer_notifier*         tx_lower_dn;
  timer_manager*                       timers;
  /// Lower-layer TX executor, mapped to the gNB `pcell_executor`.
  task_executor* rt_executor;
  /// Executor for RX, timers, upper-layer notifications and `rlc_entity::stop()` (gNB `ue_executor`).
  task_executor* ctrl_executor;
  /// Optional reporting sink. A null sink disables metrics collection.
  rlc_metrics_notifier* rlc_metrics_notif = nullptr;
  /// Optional PCAP writer with UE-side direction tags.
  rlc_pcap* pcap_writer = nullptr;
  /// Optional window pools. The entity owns any required pool the caller omits.
  rlc_drb_am_rx_window_seg_pool* drb_am_rx_pool = nullptr;
  rlc_drb_am_tx_window_seg_pool* drb_am_tx_pool = nullptr;
  rlc_drb_um_rx_window_seg_pool* drb_um_rx_pool = nullptr;
  rlc_srb_am_rx_window_seg_pool* srb_am_rx_pool = nullptr;
  rlc_srb_am_tx_window_seg_pool* srb_am_tx_pool = nullptr;
  /// Optional recycler. The entity reclaims buffers on the calling executor when no recycler is supplied.
  byte_buffer_recycler* pdu_recycler = nullptr;
};

/// Creates a UE RLC bearer with UE-side diagnostics.
std::unique_ptr<rlc_entity> create_ue_rlc_entity(const ue_rlc_entity_creation_message& msg);

} // namespace ocudu::oue
