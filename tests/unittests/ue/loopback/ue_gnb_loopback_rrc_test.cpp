// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/rrc/rrc_packed_test_messages.h"
#include "tests/test_doubles/rrc/rrc_test_messages.h"
#include "ue_gnb_loopback_fixture.h"
#include "ocudu/asn1/asn1_dispatch.h"
#include "ocudu/asn1/rrc_nr/dl_ccch_msg.h"
#include "ocudu/asn1/rrc_nr/dl_ccch_msg_ies.h"
#include "ocudu/asn1/rrc_nr/dl_dcch_msg.h"
#include "ocudu/asn1/rrc_nr/dl_dcch_msg_ies.h"
#include "ocudu/asn1/rrc_nr/ul_ccch_msg.h"
#include "ocudu/asn1/rrc_nr/ul_dcch_msg.h"
#include "ocudu/asn1/rrc_nr/ul_dcch_msg_ies.h"
#include <cstdint>
#include <utility>

namespace ocudu::oue {
namespace {

using namespace asn1::rrc_nr;

dl_ccch_msg_s make_rrc_setup()
{
  dl_ccch_msg_s msg;
  auto&         setup = msg.msg.set_c1().set_rrc_setup();
  auto&         ies   = setup.crit_exts.set_rrc_setup();
  ies.radio_bearer_cfg.srb_to_add_mod_list.push_back({.srb_id = 1});
  ies.master_cell_group = test_helpers::create_cell_group_config();
  return msg;
}

dl_dcch_msg_s make_rrc_reconfiguration(uint8_t transaction_id)
{
  dl_dcch_msg_s msg;
  auto&         recfg = msg.msg.set_c1().set_rrc_recfg();
  auto&         ies   = recfg.crit_exts.set_rrc_recfg();

  recfg.rrc_transaction_id     = transaction_id;
  ies.radio_bearer_cfg_present = true;
  ies.radio_bearer_cfg.srb_to_add_mod_list.push_back({.srb_id = 2});
  return msg;
}

template <typename Message>
void pack_rrc_message(const Message& msg, byte_buffer& packed)
{
  SCOPED_TRACE(msg.msg.c1().type().to_string());
  asn1::bit_ref writer{packed};
  ASSERT_EQ(asn1::pack(writer, msg), asn1::OCUDUASN_SUCCESS);
  ASSERT_FALSE(packed.empty());
}

template <typename Message>
void expect_decoded_message(const Message& original, const byte_buffer& packed, Message& decoded)
{
  SCOPED_TRACE(original.msg.c1().type().to_string());
  asn1::cbit_ref reader{packed};
  ASSERT_EQ(asn1::unpack(decoded, reader), asn1::OCUDUASN_SUCCESS);

  asn1::json_writer original_json;
  asn1::json_writer decoded_json;
  asn1::to_json(original_json, original);
  asn1::to_json(decoded_json, decoded);
  EXPECT_EQ(decoded_json.to_string(), original_json.to_string());
}

template <typename Message>
void expect_rrc_round_trip(const Message& original)
{
  byte_buffer packed;
  ASSERT_NO_FATAL_FAILURE(pack_rrc_message(original, packed));
  Message decoded;
  ASSERT_NO_FATAL_FAILURE(expect_decoded_message(original, packed, decoded));
}

TEST(rrc_asn1_round_trip_test, round_trips_ccch_and_dcch_messages_with_uper)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-12");

  // TS 38.331, Sections 6.2.2 and 8.3, define the CCCH and DCCH messages and their UPER encoding.
  ASSERT_NO_FATAL_FAILURE(expect_rrc_round_trip(test_helpers::create_rrc_setup_request()));
  ASSERT_NO_FATAL_FAILURE(expect_rrc_round_trip(make_rrc_setup()));
  ASSERT_NO_FATAL_FAILURE(expect_rrc_round_trip(make_rrc_reconfiguration(2)));
  ASSERT_NO_FATAL_FAILURE(expect_rrc_round_trip(test_helpers::create_ue_capability_info(1)));
}

using ue_gnb_loopback_rrc_test = ue_gnb_loopback_fixture;

TEST_F(ue_gnb_loopback_rrc_test, transfers_rrc_messages_over_protected_srb1)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-12");

  const loopback_bearer_config bearer{.rb_id     = srb_id_t::srb1,
                                      .mode      = pdcp_rlc_mode::am,
                                      .ciphering = true,
                                      .int_algo  = security::integrity_algorithm::nia2,
                                      .ciph_algo = security::ciphering_algorithm::nea2};
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer));

  constexpr uint8_t selected_plmn_id               = 2;
  constexpr uint8_t capability_transaction_id      = 1;
  constexpr uint8_t reconfiguration_transaction_id = 2;

  const auto setup_complete  = test_helpers::create_rrc_setup_complete(selected_plmn_id);
  const auto capability      = test_helpers::create_ue_capability_info(capability_transaction_id);
  const auto reconfiguration = make_rrc_reconfiguration(reconfiguration_transaction_id);

  // TS 38.331, Sections 6.2.2 and 8.2, place these DCCH messages in PDCP SDUs on SRB1.
  byte_buffer packed_setup_complete;
  byte_buffer packed_capability;
  byte_buffer packed_reconfiguration;
  ASSERT_NO_FATAL_FAILURE(pack_rrc_message(setup_complete, packed_setup_complete));
  ASSERT_NO_FATAL_FAILURE(pack_rrc_message(capability, packed_capability));
  ASSERT_NO_FATAL_FAILURE(pack_rrc_message(reconfiguration, packed_reconfiguration));
  send_ul_sdu(std::move(packed_setup_complete));
  send_ul_sdu(std::move(packed_capability));
  send_dl_sdu(std::move(packed_reconfiguration));
  // The second tick lets uplink carry the RLC AM status for the downlink SDU.
  advance_ms(2);

  const auto& ul_sdus = received_ul_sdus();
  const auto& dl_sdus = received_dl_sdus();
  ASSERT_EQ(ul_sdus.size(), 2U);
  ASSERT_EQ(dl_sdus.size(), 1U);
  EXPECT_TRUE(ul_sdus[0].integrity_verified);
  EXPECT_TRUE(ul_sdus[1].integrity_verified);
  EXPECT_TRUE(dl_sdus[0].integrity_verified);
  EXPECT_TRUE(gnb.capture.control_events.empty());
  EXPECT_TRUE(ue.capture.control_events.empty());

  ul_dcch_msg_s decoded_setup_complete;
  ASSERT_NO_FATAL_FAILURE(expect_decoded_message(setup_complete, ul_sdus[0].sdu, decoded_setup_complete));
  ASSERT_EQ(decoded_setup_complete.msg.type(), ul_dcch_msg_type_c::types::c1);
  ASSERT_EQ(decoded_setup_complete.msg.c1().type(), ul_dcch_msg_type_c::c1_c_::types::rrc_setup_complete);
  const auto& setup_complete_msg = decoded_setup_complete.msg.c1().rrc_setup_complete();
  EXPECT_EQ(setup_complete_msg.rrc_transaction_id, 0);
  ASSERT_EQ(setup_complete_msg.crit_exts.type(), rrc_setup_complete_s::crit_exts_c_::types::rrc_setup_complete);
  EXPECT_EQ(setup_complete_msg.crit_exts.rrc_setup_complete().sel_plmn_id, selected_plmn_id);

  ul_dcch_msg_s decoded_capability;
  ASSERT_NO_FATAL_FAILURE(expect_decoded_message(capability, ul_sdus[1].sdu, decoded_capability));
  ASSERT_EQ(decoded_capability.msg.type(), ul_dcch_msg_type_c::types::c1);
  ASSERT_EQ(decoded_capability.msg.c1().type(), ul_dcch_msg_type_c::c1_c_::types::ue_cap_info);
  const auto& capability_msg = decoded_capability.msg.c1().ue_cap_info();
  EXPECT_EQ(capability_msg.rrc_transaction_id, capability_transaction_id);
  ASSERT_EQ(capability_msg.crit_exts.type(), ue_cap_info_s::crit_exts_c_::types::ue_cap_info);
  const auto& capability_ies = capability_msg.crit_exts.ue_cap_info();
  ASSERT_TRUE(capability_ies.ue_cap_rat_container_list_present);
  ASSERT_EQ(capability_ies.ue_cap_rat_container_list.size(), 1U);
  EXPECT_EQ(capability_ies.ue_cap_rat_container_list[0].rat_type, rat_type_opts::nr);
  EXPECT_FALSE(capability_ies.ue_cap_rat_container_list[0].ue_cap_rat_container.empty());

  dl_dcch_msg_s decoded_reconfiguration;
  ASSERT_NO_FATAL_FAILURE(expect_decoded_message(reconfiguration, dl_sdus[0].sdu, decoded_reconfiguration));
  ASSERT_EQ(decoded_reconfiguration.msg.type(), dl_dcch_msg_type_c::types::c1);
  ASSERT_EQ(decoded_reconfiguration.msg.c1().type(), dl_dcch_msg_type_c::c1_c_::types::rrc_recfg);
  const auto& reconfiguration_msg = decoded_reconfiguration.msg.c1().rrc_recfg();
  EXPECT_EQ(reconfiguration_msg.rrc_transaction_id, reconfiguration_transaction_id);
  ASSERT_EQ(reconfiguration_msg.crit_exts.type(), rrc_recfg_s::crit_exts_c_::types::rrc_recfg);
  const auto& reconfiguration_ies = reconfiguration_msg.crit_exts.rrc_recfg();
  ASSERT_TRUE(reconfiguration_ies.radio_bearer_cfg_present);
  const auto& srbs = reconfiguration_ies.radio_bearer_cfg.srb_to_add_mod_list;
  ASSERT_EQ(srbs.size(), 1U);
  EXPECT_EQ(srbs[0].srb_id, 2);
}

} // namespace
} // namespace ocudu::oue
