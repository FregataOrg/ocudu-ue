// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ocudu/ue/l1_l2/ue_l1_l2_interface.h"
#include <gtest/gtest.h>
#include <type_traits>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

class gateway_stub final : public ue_l1_gateway
{
public:
  void              start_cell_search(const ue_cell_search_request&) override {}
  void              configure_cell_common(const ue_cell_common_config&) override {}
  void              configure_cell_dedicated(const ue_cell_dedicated_config&) override {}
  void              set_monitored_rntis(ue_cell_id_t, span<const rnti_t>) override {}
  ue_l1_timing_info get_timing_info(ue_cell_id_t) const override { return {}; }
  void              reset_l1() override {}
  void              send_prach_tx(const ue_prach_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void              send_pusch_tx(const ue_pusch_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void              send_pucch_tx(const ue_pucch_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void              set_timing_advance(const ue_absolute_timing_advance&) OCUDU_RTSAN_NONBLOCKING override {}
  void              set_timing_advance(const ue_relative_timing_advance&) OCUDU_RTSAN_NONBLOCKING override {}
  void              flush_dl_harq(ue_cell_id_t) OCUDU_RTSAN_NONBLOCKING override {}
};

class notifier_stub final : public ue_l1_notifier
{
public:
  void on_slot_indication(slot_point) OCUDU_RTSAN_NONBLOCKING override {}
  void on_ul_grant(const ue_ul_grant_info&) OCUDU_RTSAN_NONBLOCKING override {}
  void on_dl_pdsch(ue_dl_pdsch_indication&&) OCUDU_RTSAN_NONBLOCKING override {}
  void on_cell_search_result(const ue_cell_search_result&) override {}
  void on_mib_indication(const ue_mib_indication&) override {}
  void on_sync_status(ue_cell_id_t, slot_point, ue_sync_status) override {}
  void on_rrm_measurement(const ue_rrm_measurement_indication&) override {}
};

static_assert(!std::is_abstract_v<gateway_stub>);
static_assert(!std::is_abstract_v<notifier_stub>);
static_assert(std::is_nothrow_move_constructible_v<ue_prach_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_pusch_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_pucch_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_ul_grant_info>);
static_assert(std::is_nothrow_move_constructible_v<ue_dl_pdsch_indication>);
static_assert(std::is_nothrow_move_constructible_v<ue_absolute_timing_advance>);
static_assert(std::is_nothrow_move_constructible_v<ue_relative_timing_advance>);
static_assert(std::is_same_v<decltype(ue_pusch_tx_request::transport_block), span<const uint8_t>>);

} // namespace

TEST(ue_l1_l2_interface_test, cell_scoped_messages_default_to_pcell)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  EXPECT_EQ(ue_cell_id_t{}, 0);
  EXPECT_EQ(ue_cell_search_candidate{}.cell_id, 0);
  EXPECT_EQ(ue_cell_common_config{}.cell_id, 0);
  EXPECT_EQ(ue_cell_dedicated_config{}.cell_id, 0);
  EXPECT_EQ(ue_prach_tx_request{}.cell_id, 0);
  EXPECT_EQ(ue_pusch_tx_request{}.cell_id, 0);
  EXPECT_EQ(ue_pucch_tx_request{}.cell_id, 0);
  EXPECT_EQ(ue_ul_grant_info{}.cell_id, 0);
  EXPECT_EQ(ue_dl_pdsch_indication{}.cell_id, 0);
  EXPECT_EQ(ue_absolute_timing_advance{}.cell_id, 0);
  EXPECT_EQ(ue_relative_timing_advance{}.cell_id, 0);
  EXPECT_EQ(ue_mib_indication{}.cell_id, 0);
  EXPECT_EQ(ue_rrm_measurement_indication{}.cell_id, 0);
}

TEST(ue_l1_l2_interface_test, broadcast_bypasses_unicast_harq)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  ue_dl_pdsch_indication sib1;
  sib1.rnti = rnti_t::SI_RNTI;

  // TS 38.321, Section 5.3.2.2 distinguishes the broadcast and unicast HARQ processes.
  EXPECT_FALSE(sib1.harq.has_value());
  EXPECT_FALSE(ue_dl_harq_info{}.pucch_resource_indicator.has_value());
}

TEST(ue_l1_l2_interface_test, cell_search_and_uci_have_fixed_capacity)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  const ue_cell_search_result search;
  const ue_pucch_tx_request   uci;

  EXPECT_EQ(search.status, ue_cell_search_status::not_found);
  EXPECT_TRUE(search.cells.empty());
  EXPECT_EQ(search.cells.capacity(), 8U);
  EXPECT_EQ(ue_monitored_rnti_list::capacity(), 8U);
  EXPECT_TRUE(uci.harq_ack.empty());
  EXPECT_EQ(uci.harq_ack.capacity(), 16U);
  EXPECT_FALSE(uci.sr.has_value());
  EXPECT_FALSE(uci.csi.has_value());
  EXPECT_EQ(ue_cell_dedicated_config{}.dl_data_to_ul_ack.capacity(), 8U);
  EXPECT_EQ(ue_cell_dedicated_config{}.sr_resources.capacity(), MAX_NOF_SR_RESOURCES);
}

TEST(ue_l1_l2_interface_test, slot_timing_and_command_widths_are_explicit)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  const gateway_stub   gateway;
  const ue_l1_gateway& endpoint = gateway;
  EXPECT_EQ(endpoint.get_timing_info().max_dl_result_delay_slots.value(), 0U);
  EXPECT_EQ(endpoint.get_timing_info().min_tx_lead_slots.value(), 0U);

  // TS 38.321, Sections 6.2.3 and 6.1.3.4 define the RAR and MAC CE field widths.
  EXPECT_EQ(decltype(ue_absolute_timing_advance::command)::max(), 4095U);
  EXPECT_EQ(decltype(ue_relative_timing_advance::command)::max(), 63U);
  EXPECT_EQ(decltype(ue_mib_indication::sfn)::max(), 1023U);
  EXPECT_FALSE(ue_pusch_tx_request{}.is_msg3());
}
