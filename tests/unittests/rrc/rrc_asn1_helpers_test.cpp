// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.h"
#include "lib/rrc/ue/rrc_asn1_converters.h"
#include "ocudu/asn1/asn1_utils.h"
#include "ocudu/asn1/rrc_nr/ul_dcch_msg_ies.h"
#include "ocudu/ran/five_g_s_tmsi.h"
#include <gtest/gtest.h>
#include <set>

using namespace ocudu;
using namespace ocudu::ocucp;

/// Test five-g-s-tmsi conversion
TEST(rrc_asn1_helpers_test, test_five_g_s_tmsi_converter_for_valid_five_g_s_tmsi)
{
  // use known a Five-G-S-TMSI
  asn1::fixed_bitstring<48> asn1_five_g_s_tmsi;
  asn1_five_g_s_tmsi.from_number(278099133963U);

  five_g_s_tmsi_t five_g_s_tmsi = asn1_to_five_g_s_tmsi(asn1_five_g_s_tmsi);

  ASSERT_EQ(1U, five_g_s_tmsi.get_amf_set_id());
  ASSERT_EQ(0U, five_g_s_tmsi.get_amf_pointer());
  ASSERT_EQ(3221227019U, five_g_s_tmsi.get_five_g_tmsi());
}

/// Test five-g-s-tmsi conversion with concatenation
TEST(rrc_asn1_helpers_test, test_five_g_s_tmsi_concatenation_for_valid_five_g_s_tmsi)
{
  // use known Five-G-S-TMSI-Par1 and Five-G-S-TMSI-Part2
  asn1::fixed_bitstring<39> asn1_five_g_s_tmsi_part1;
  asn1_five_g_s_tmsi_part1.from_number(278099133963);

  asn1::fixed_bitstring<9> asn1_five_g_s_tmsi_part_2;
  asn1_five_g_s_tmsi_part_2.from_number(0);

  five_g_s_tmsi_t five_g_s_tmsi = asn1_to_five_g_s_tmsi(asn1_five_g_s_tmsi_part1, asn1_five_g_s_tmsi_part_2);

  ASSERT_EQ(1U, five_g_s_tmsi.get_amf_set_id());
  ASSERT_EQ(0U, five_g_s_tmsi.get_amf_pointer());
  ASSERT_EQ(3221227019U, five_g_s_tmsi.get_five_g_tmsi());
}

/// Test amf-identifier decoding
TEST(rrc_asn1_helpers_test, test_amf_identifier_converter_for_valid_amf_id)
{
  // use known a amf-identifier
  asn1::rrc_nr::registered_amf_s registered_amf;
  registered_amf.amf_id.from_number(0xf511b2);

  amf_identifier_t amf_id = asn1_to_amf_identifier(registered_amf.amf_id);

  ASSERT_EQ(245U, amf_id.amf_region_id);
  ASSERT_EQ(70U, amf_id.amf_set_id);
  ASSERT_EQ(50U, amf_id.amf_pointer);
}

/// Spike/research mode: verify the UE Capability Enquiry requests every RAT type (NR, EN-DC/NR-DC, LTE) with no
/// band/frequency filter, so the UE reports its full, unrestricted capabilities.
TEST(rrc_asn1_helpers_test, test_fill_ue_capability_enquiry_requests_every_rat_type_with_no_filter)
{
  asn1::rrc_nr::ue_cap_enquiry_s ue_cap_enquiry;
  ocucp::fill_asn1_rrc_ue_capability_enquiry(ue_cap_enquiry, /*rrc_transaction_id=*/3);

  ASSERT_EQ(ue_cap_enquiry.rrc_transaction_id, 3);

  const auto& req_list = ue_cap_enquiry.crit_exts.ue_cap_enquiry().ue_cap_rat_request_list;
  ASSERT_EQ(req_list.size(), 3);

  std::set<asn1::rrc_nr::rat_type_opts::options> requested_rats;
  for (const auto& req : req_list) {
    requested_rats.insert(req.rat_type.value);
    // No filter: the UE should report unrestricted capabilities for every band/technology.
    EXPECT_EQ(req.cap_request_filt.length(), 0);
  }
  EXPECT_EQ(requested_rats.count(asn1::rrc_nr::rat_type_opts::nr), 1U);
  EXPECT_EQ(requested_rats.count(asn1::rrc_nr::rat_type_opts::eutra_nr), 1U);
  EXPECT_EQ(requested_rats.count(asn1::rrc_nr::rat_type_opts::eutra), 1U);
}
