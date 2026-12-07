// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ue/rlc/ue_rlc_factory.h"
#include "ocudu/rlc/rlc_factory.h"
#include "ocudu/rlc/rlc_resource_defaults.h"
#include "ocudu/rlc/rlc_window_seg_pool_factory.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/math/math_utils.h"
#include <algorithm>
#include <optional>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

/// RLC entity with owned fallbacks for omitted dependencies.
class ue_rlc_entity final : public rlc_entity
{
public:
  explicit ue_rlc_entity(rlc_entity_creation_message msg)
  {
    static null_rlc_pcap disabled_pcap;
    if (msg.pcap_writer == nullptr) {
      msg.pcap_writer = &disabled_pcap;
    }
    if (msg.rlc_metrics_notif == nullptr) {
      msg.config.metrics_period = timer_duration::zero();
    }

    unsigned recycler_capacity = 1;
    switch (msg.config.mode) {
      case rlc_mode::tm:
        recycler_capacity = msg.config.tm.tx.queue_size;
        break;
      case rlc_mode::um_unidir_dl:
      case rlc_mode::um_unidir_ul:
      case rlc_mode::um_bidir: {
        recycler_capacity = msg.config.um.tx.queue_size;
        if (msg.drb_um_rx_pool == nullptr) {
          const unsigned window = window_size(to_number(msg.config.um.rx.sn_field_length));
          rx_pool               = make_rlc_drb_rx_window_seg_pool(divide_ceil(window, rlc_drb_rx_window_seg_size),
                                                    rlc_drb_rx_window_seg_size);
          msg.drb_um_rx_pool    = &rx_pool->get_pool_of_type<rlc_rx_um_sdu_info>();
        }
        break;
      }
      case rlc_mode::am: {
        const bool     is_srb    = msg.rb_id.is_srb();
        const unsigned tx_window = window_size(to_number(msg.config.am.tx.sn_field_length));
        recycler_capacity        = std::max(msg.config.am.tx.queue_size, tx_window);

        auto*& am_rx_pool = is_srb ? msg.srb_am_rx_pool : msg.drb_am_rx_pool;
        auto*& am_tx_pool = is_srb ? msg.srb_am_tx_pool : msg.drb_am_tx_pool;
        if (am_rx_pool == nullptr) {
          const unsigned window       = window_size(to_number(msg.config.am.rx.sn_field_length));
          const unsigned seg_size     = is_srb ? rlc_srb_rx_window_seg_size : rlc_drb_rx_window_seg_size;
          const unsigned nof_segments = divide_ceil(window, seg_size);
          rx_pool                     = is_srb ? make_rlc_srb_rx_window_seg_pool(nof_segments, seg_size)
                                               : make_rlc_drb_rx_window_seg_pool(nof_segments, seg_size);
          am_rx_pool                  = &rx_pool->get_pool_of_type<rlc_rx_am_sdu_info>();
        }
        if (am_tx_pool == nullptr) {
          const unsigned seg_size     = is_srb ? rlc_srb_tx_window_seg_size : rlc_drb_tx_window_seg_size;
          const unsigned nof_segments = divide_ceil(tx_window, seg_size);
          tx_pool                     = is_srb ? make_rlc_srb_tx_window_seg_pool(nof_segments, seg_size)
                                               : make_rlc_drb_tx_window_seg_pool(nof_segments, seg_size);
          am_tx_pool                  = &tx_pool->get_pool_of_type<rlc_tx_am_sdu_info>();
        }
        break;
      }
      default:
        break;
    }

    if (msg.pdu_recycler == nullptr) {
      // Reclaim locally so no deferred task can outlive the owned recycler.
      recycler.emplace(recycler_executor, std::max(1U, recycler_capacity), ocudulog::fetch_basic_logger("RLC"));
      msg.pdu_recycler = &*recycler;
    }
    entity = create_rlc_entity(msg);
  }

  void                               stop() override { entity->stop(); }
  rlc_tx_upper_layer_data_interface* get_tx_upper_layer_data_interface() override
  {
    return entity->get_tx_upper_layer_data_interface();
  }
  rlc_tx_lower_layer_interface* get_tx_lower_layer_interface() override
  {
    return entity->get_tx_lower_layer_interface();
  }
  rlc_rx_lower_layer_interface* get_rx_lower_layer_interface() override
  {
    return entity->get_rx_lower_layer_interface();
  }
  rlc_metrics get_metrics() override { return entity->get_metrics(); }

private:
  inline_task_executor                                          recycler_executor;
  std::optional<byte_buffer_recycler>                           recycler;
  std::unique_ptr<rlc_drb_rx_window_seg_pool, rlc_pool_deleter> rx_pool;
  std::unique_ptr<rlc_drb_tx_window_seg_pool, rlc_pool_deleter> tx_pool;
  std::unique_ptr<rlc_entity>                                   entity;
};

} // namespace

std::unique_ptr<rlc_entity> ocudu::oue::create_ue_rlc_entity(const ue_rlc_entity_creation_message& msg)
{
  return std::make_unique<ue_rlc_entity>(rlc_entity_creation_message{
      .gnb_du_id         = gnb_du_id_t::min,
      .ue_index          = to_du_ue_index(0),
      .rb_id             = msg.rb_id,
      .config            = msg.config,
      .rx_upper_dn       = msg.rx_upper_dn,
      .tx_upper_dn       = msg.tx_upper_dn,
      .tx_upper_cn       = msg.tx_upper_cn,
      .tx_lower_dn       = msg.tx_lower_dn,
      .timers            = msg.timers,
      .pcell_executor    = msg.rt_executor,
      .ue_executor       = msg.ctrl_executor,
      .rlc_metrics_notif = msg.rlc_metrics_notif,
      .pcap_writer       = msg.pcap_writer,
      .drb_am_rx_pool    = msg.drb_am_rx_pool,
      .drb_am_tx_pool    = msg.drb_am_tx_pool,
      .drb_um_rx_pool    = msg.drb_um_rx_pool,
      .srb_am_rx_pool    = msg.srb_am_rx_pool,
      .srb_am_tx_pool    = msg.srb_am_tx_pool,
      .pdu_recycler      = msg.pdu_recycler,
      .role              = rlc_entity_role::ue,
  });
}
