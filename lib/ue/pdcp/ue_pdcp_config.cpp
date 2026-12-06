// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ue/pdcp/ue_pdcp_config.h"
#include "ocudu/pdcp/pdcp_factory.h"

using namespace ocudu;
using namespace ocudu::oue;

static pdcp_config make_ue_pdcp_config(pdcp_rb_type       rb_type,
                                       pdcp_sn_size       sn_size,
                                       pdcp_rlc_mode      rlc_mode,
                                       pdcp_discard_timer discard_timer,
                                       pdcp_t_reordering  t_reordering,
                                       bool               integrity_required,
                                       bool               ciphering_required)
{
  pdcp_config config{};
  config.rb_type                       = rb_type;
  config.rlc_mode                      = rlc_mode;
  config.header_compression            = std::nullopt;
  config.integrity_protection_required = integrity_required;
  config.ciphering_required            = ciphering_required;

  // PDCP security uses the direction of the transmission, as per TS 38.323, Sections 5.8 and 5.9.
  config.tx = {.sn_size                = sn_size,
               .direction              = pdcp_security_direction::uplink,
               .discard_timer          = discard_timer,
               .status_report_required = false};
  config.rx = {.sn_size               = sn_size,
               .direction             = pdcp_security_direction::downlink,
               .out_of_order_delivery = false,
               .t_reordering          = t_reordering};

  config.custom.metrics_period   = timer_duration::zero();
  config.custom.metrics_notifier = nullptr;
  config.custom.tx.max_count     = {pdcp_tx_default_max_count_notify, pdcp_tx_default_max_count_hard};
  config.custom.tx.warn_on_drop  = false;
  config.custom.tx.test_mode     = false;
  config.custom.rx.max_count     = {pdcp_rx_default_max_count_notify, pdcp_rx_default_max_count_hard};
  config.custom.rx.warn_on_drop  = false;
  return config;
}

pdcp_config ocudu::oue::make_ue_srb_pdcp_config()
{
  return make_ue_pdcp_config(pdcp_rb_type::srb,
                             pdcp_sn_size::size12bits,
                             pdcp_rlc_mode::am,
                             pdcp_discard_timer::infinity,
                             pdcp_t_reordering::infinity,
                             true,
                             true);
}

pdcp_config ocudu::oue::make_ue_drb_pdcp_config(pdcp_sn_size       sn_size,
                                                pdcp_rlc_mode      rlc_mode,
                                                pdcp_discard_timer discard_timer,
                                                pdcp_t_reordering  t_reordering,
                                                bool               integrity_required,
                                                bool               ciphering_required)
{
  return make_ue_pdcp_config(
      pdcp_rb_type::drb, sn_size, rlc_mode, discard_timer, t_reordering, integrity_required, ciphering_required);
}

std::unique_ptr<pdcp_entity> ocudu::oue::create_ue_pdcp_entity(const ue_pdcp_entity_creation_message& msg)
{
  pdcp_entity_creation_message shared_msg{
      .ue_index              = 0,
      .rb_id                 = msg.rb_id,
      .config                = msg.config,
      .tx_lower              = &msg.tx_lower,
      .tx_upper_cn           = &msg.tx_upper_cn,
      .rx_upper_dn           = &msg.rx_upper_dn,
      .rx_upper_cn           = &msg.rx_upper_cn,
      .ue_ctrl_timer_factory = msg.ctrl_timer_factory,
      // The shared factory names the TX and RX executors from the gNB perspective.
      .ue_dl_executor         = &msg.ul_executor,
      .ue_ul_executor         = &msg.dl_executor,
      .ue_ctrl_executor       = &msg.ctrl_executor,
      .crypto_executor        = &msg.crypto_executor,
      .max_nof_crypto_workers = msg.max_nof_crypto_workers,
  };
  return create_pdcp_entity(shared_msg);
}
