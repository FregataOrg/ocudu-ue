// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ocudu/adt/byte_buffer_recycler.h"
#include "ocudu/asn1/rrc_nr/bcch_bch_msg.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/pcap/rlc_pcap.h"
#include "ocudu/pdcp/pdcp_factory.h"
#include "ocudu/rlc/rlc_factory.h"
#include "ocudu/rlc/rlc_srb_config_factory.h"
#include "ocudu/security/security.h"
#include "ocudu/support/executors/inline_task_executor.h"
#include "ocudu/support/timers.h"
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

class l2_notifiers final : public pdcp_tx_lower_notifier,
                           public pdcp_tx_upper_control_notifier,
                           public pdcp_rx_upper_data_notifier,
                           public pdcp_rx_upper_control_notifier,
                           public rlc_rx_upper_layer_data_notifier,
                           public rlc_tx_upper_layer_data_notifier,
                           public rlc_tx_upper_layer_control_notifier,
                           public rlc_tx_lower_layer_notifier
{
public:
  void on_new_pdu(byte_buffer, bool) override {}
  void on_discard_pdu(uint32_t) override {}
  void on_new_sdu(byte_buffer, bool) override {}
  void on_protocol_failure() override {}
  void on_integrity_failure() override {}
  void on_max_count_reached() override {}
  void on_resume_required() override {}

  void on_new_sdu(byte_buffer_chain) override {}
  void on_transmitted_sdu(uint32_t, uint32_t) override {}
  void on_delivered_sdu(uint32_t) override {}
  void on_retransmitted_sdu(uint32_t) override {}
  void on_delivered_retransmitted_sdu(uint32_t) override {}
  void on_protocol_failure(rb_id_t) override {}
  void on_max_retx(rb_id_t) override {}
  void on_buffer_state_update(const rlc_buffer_state&) override {}
};

} // namespace

TEST(ue_l2_base_link_test, reused_libraries_link_and_run)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-01");

  timer_manager timers;
  EXPECT_EQ(timers.nof_running_timers(), 0U);

  auto& logger = ocudulog::fetch_basic_logger("UE-L2-BASE");
  EXPECT_EQ(ocudulog::find_logger<ocudulog::basic_logger>("UE-L2-BASE"), &logger);

  inline_task_executor         executor;
  l2_notifiers                 notifiers;
  pdcp_entity_creation_message pdcp_msg{
      .ue_index               = 0,
      .rb_id                  = srb_id_t::srb1,
      .config                 = pdcp_make_default_srb_config(),
      .tx_lower               = &notifiers,
      .tx_upper_cn            = &notifiers,
      .rx_upper_dn            = &notifiers,
      .rx_upper_cn            = &notifiers,
      .ue_ctrl_timer_factory  = timer_factory{timers, executor},
      .ue_dl_executor         = &executor,
      .ue_ul_executor         = &executor,
      .ue_ctrl_executor       = &executor,
      .crypto_executor        = &executor,
      .max_nof_crypto_workers = 1,
  };
  auto pdcp = create_pdcp_entity(pdcp_msg);
  ASSERT_NE(pdcp, nullptr);
  EXPECT_EQ(pdcp->get_tx_upper_control_interface().get_sn_size(), pdcp_msg.config.tx.sn_size);

  auto pcap = create_null_rlc_pcap();
  ASSERT_NE(pcap, nullptr);
  EXPECT_FALSE(pcap->is_write_enabled());

  byte_buffer_recycler              recycler(executor, 8, logger);
  const rlc_entity_creation_message rlc_msg{
      .gnb_du_id         = gnb_du_id_t::min,
      .ue_index          = to_du_ue_index(0),
      .rb_id             = srb_id_t::srb0,
      .config            = make_default_srb0_rlc_config(),
      .rx_upper_dn       = &notifiers,
      .tx_upper_dn       = &notifiers,
      .tx_upper_cn       = &notifiers,
      .tx_lower_dn       = &notifiers,
      .timers            = &timers,
      .pcell_executor    = &executor,
      .ue_executor       = &executor,
      .rlc_metrics_notif = nullptr,
      .pcap_writer       = pcap.get(),
      .pdu_recycler      = &recycler,
  };
  auto rlc = create_rlc_entity(rlc_msg);
  ASSERT_NE(rlc, nullptr);
  EXPECT_EQ(rlc->get_tx_lower_layer_interface()->get_buffer_state().pending_bytes, 0U);
  rlc->stop();

  security::sec_key key{};
  key.back() = 0x5a;
  security::sec_128_key expected_key{};
  expected_key.back() = key.back();
  EXPECT_EQ(security::truncate_key(key), expected_key);

  asn1::rrc_nr::bcch_bch_msg_s message;
  auto&                        mib = message.msg.set_mib();
  mib.sys_frame_num.from_number(21);
  mib.sub_carrier_spacing_common = asn1::rrc_nr::mib_s::sub_carrier_spacing_common_opts::scs15or60;
  mib.dmrs_type_a_position       = asn1::rrc_nr::mib_s::dmrs_type_a_position_opts::pos2;
  mib.cell_barred                = asn1::rrc_nr::mib_s::cell_barred_opts::not_barred;
  mib.intra_freq_resel           = asn1::rrc_nr::mib_s::intra_freq_resel_opts::allowed;

  byte_buffer   encoded;
  asn1::bit_ref writer(encoded);
  ASSERT_EQ(asn1::pack(writer, message), asn1::OCUDUASN_SUCCESS);
  ASSERT_GT(writer.distance_bytes(), 0);

  asn1::rrc_nr::bcch_bch_msg_s decoded;
  asn1::cbit_ref               reader(encoded);
  ASSERT_EQ(asn1::unpack(decoded, reader), asn1::OCUDUASN_SUCCESS);
  ASSERT_EQ(decoded.msg.type().value, asn1::rrc_nr::bcch_bch_msg_type_c::types_opts::mib);
  EXPECT_EQ(decoded.msg.mib().sys_frame_num.to_number(), 21U);
}
