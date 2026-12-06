// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "lib/pdcp/pdcp_tx_window.h"
#include "lib/rlc/rlc_am_pdu.h"
#include "tests/ocudu_test_requirements.h"
#include "ocudu/asn1/rrc_nr/bcch_bch_msg.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/pcap/rlc_pcap.h"
#include "ocudu/security/security.h"
#include "ocudu/support/timers.h"
#include <gtest/gtest.h>

using namespace ocudu;

TEST(ue_l2_base_link_test, reused_libraries_link_and_run)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-01");

  timer_manager timers;
  EXPECT_EQ(timers.nof_running_timers(), 0U);

  auto& logger = ocudulog::fetch_basic_logger("UE-L2-BASE");
  EXPECT_EQ(ocudulog::find_logger<ocudulog::basic_logger>("UE-L2-BASE"), &logger);

  const pdcp_config pdcp_cfg = pdcp_make_default_srb_config();
  pdcp_tx_window    tx_window(
      pdcp_cfg.rb_type, pdcp_cfg.rlc_mode, pdcp_cfg.tx.sn_size, {"UE-L2-BASE", {0, srb_id_t::srb1, "TX"}});
  EXPECT_EQ(tx_window.get_nof_sdus(), 0U);

  rlc_rx_am_config rlc_cfg{};
  rlc_cfg.sn_field_length = rlc_am_sn_size::size12bits;
  rlc_am_status_pdu status(rlc_cfg.sn_field_length);
  status.ack_sn = 7;
  EXPECT_TRUE(status.is_valid());
  status.reset();
  EXPECT_FALSE(status.is_valid());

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

  auto pcap = create_null_rlc_pcap();
  ASSERT_NE(pcap, nullptr);
  EXPECT_FALSE(pcap->is_write_enabled());
}
