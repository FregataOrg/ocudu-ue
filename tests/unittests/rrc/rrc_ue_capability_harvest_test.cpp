// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

// Spike/research mode: verifies that when rrc_ue_cfg_t::capability_harvest_mode is enabled, the RRC UE requests
// capabilities right after RRC Setup Complete and releases the UE, without ever establishing AS security or
// contacting NGAP. The actual RAT types/filters requested by the enquiry are covered separately, against
// fill_asn1_rrc_ue_capability_enquiry() directly, in rrc_asn1_helpers_test.cpp — the wire PDU here is PDCP-protected
// and can't be decoded as raw RRC ASN.1.

#include "rrc_ue_test_helpers.h"
#include "ocudu/asn1/rrc_nr/ul_dcch_msg.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ocucp;

class rrc_ue_capability_harvest_test : public rrc_ue_test_helper, public ::testing::Test
{
protected:
  static void SetUpTestSuite() { ocudulog::init(); }

  void SetUp() override { init(/*capability_harvest_mode=*/true); }

  void TearDown() override
  {
    // Flush logger after each test.
    ocudulog::flush();
  }

  /// Injects a synthetic UECapabilityInformation on SRB1. Since capability_harvest_mode never establishes AS
  /// security, PDCP on SRB1 runs with null ciphering/integrity: the wire format is a plain 12-bit-SN header (2
  /// bytes) + the raw RRC PDU + an all-zero MAC-I (4 bytes) — anything else is flagged as an integrity failure and
  /// dropped. The inner capability container content doesn't need to be a valid NR capability encoding: an EUTRA
  /// container is used here, which is only logged, not decoded, by rrc_ue_capability_transfer_procedure.
  void receive_capability_information(uint8_t transaction_id, uint8_t sn)
  {
    asn1::rrc_nr::ul_dcch_msg_s msg;
    msg.msg.set_c1().set_ue_cap_info();
    asn1::rrc_nr::ue_cap_info_s& ue_cap_info = msg.msg.c1().ue_cap_info();
    ue_cap_info.rrc_transaction_id           = transaction_id;

    asn1::rrc_nr::ue_cap_info_ies_s& ies  = ue_cap_info.crit_exts.set_ue_cap_info();
    ies.ue_cap_rat_container_list_present = true;

    asn1::rrc_nr::ue_cap_rat_container_s container;
    container.rat_type              = asn1::rrc_nr::rat_type_opts::eutra;
    container.ue_cap_rat_container = byte_buffer::create({0xde, 0xad, 0xbe, 0xef}).value();
    ies.ue_cap_rat_container_list.push_back(container);

    byte_buffer   rrc_pdu;
    asn1::bit_ref bref(rrc_pdu);
    ASSERT_EQ(msg.pack(bref), asn1::OCUDUASN_SUCCESS);

    byte_buffer pdcp_pdu;
    ASSERT_TRUE(pdcp_pdu.append(uint8_t{0x00}));
    ASSERT_TRUE(pdcp_pdu.append(sn));
    ASSERT_TRUE(pdcp_pdu.append(rrc_pdu));
    ASSERT_TRUE(pdcp_pdu.append({0x00, 0x00, 0x00, 0x00}));

    pdcp_ctx->handle_ul_dcch_pdu(srb_id_t::srb1, std::move(pdcp_pdu));
  }
};

TEST_F(rrc_ue_capability_harvest_test, when_setup_completes_then_capability_enquiry_sent_before_any_security)
{
  receive_setup_request();

  ASSERT_EQ(get_srb0_pdu_type(), asn1::rrc_nr::dl_ccch_msg_type_c::c1_c_::types::rrc_setup);
  check_srb1_exists();

  receive_setup_complete();

  // Capability enquiry must have been sent immediately, without any security procedure and without ever notifying
  // NGAP of an Initial UE Message.
  ASSERT_FALSE(rrc_ue_ngap_notifier.initial_ue_msg_received);
  check_ue_release_not_requested();
  check_rrc_ue_enquiry_pdu();

  // Transaction id 1 and SN 1: RRC Setup consumed transaction/count 0, capability enquiry is the next of each.
  receive_capability_information(/*transaction_id=*/1, /*sn=*/1);

  // The UE must be released once capabilities were harvested, still without ever contacting NGAP.
  check_ue_release_requested();
  ASSERT_FALSE(rrc_ue_ngap_notifier.initial_ue_msg_received);
}
