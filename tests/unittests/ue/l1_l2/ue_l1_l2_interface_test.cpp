// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ocudu/ue/l1_l2/ue_l1_l2_interface.h"
#include <gtest/gtest.h>
#include <optional>
#include <type_traits>
#include <variant>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

class gateway_stub final : public ue_l1_gateway
{
public:
  void              start_cell_search(const ue_cell_search_request&) override {}
  void              configure_cell_common(const ue_cell_common_config&) override {}
  void              configure_cell_dedicated(const ue_cell_dedicated_config&) override {}
  ue_l1_timing_info get_timing_info(ue_cell_id_t) const override { return {ue_slot_count{1}, ue_slot_count{2}}; }
  void              reset_l1() override {}
  void set_monitored_rntis(ue_cell_id_t, slot_point, const ue_monitored_rnti_list&) OCUDU_RTSAN_NONBLOCKING override {}
  void send_prach_tx(const ue_prach_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void send_pusch_tx(const ue_pusch_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void send_pucch_tx(const ue_pucch_tx_request&) OCUDU_RTSAN_NONBLOCKING override {}
  void set_timing_advance(const ue_absolute_timing_advance&) OCUDU_RTSAN_NONBLOCKING override {}
  void set_timing_advance(const ue_relative_timing_advance&) OCUDU_RTSAN_NONBLOCKING override {}
  void flush_dl_harq(ue_cell_id_t) OCUDU_RTSAN_NONBLOCKING override {}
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
static_assert(std::is_trivially_copyable_v<ue_monitored_rnti>);
static_assert(std::is_nothrow_copy_assignable_v<ue_monitored_rnti_list>);
static_assert(std::is_nothrow_move_constructible_v<ue_monitored_rnti_list>);
static_assert(std::is_nothrow_move_constructible_v<ue_prach_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_pusch_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_pucch_tx_request>);
static_assert(std::is_nothrow_move_constructible_v<ue_ul_grant_info>);
static_assert(std::is_nothrow_move_constructible_v<ue_dl_pdsch_indication>);
static_assert(std::is_nothrow_move_constructible_v<ue_absolute_timing_advance>);
static_assert(std::is_nothrow_move_constructible_v<ue_relative_timing_advance>);
static_assert(std::is_same_v<decltype(ue_pusch_allocation::vrbs), std::variant<vrb_interval, vrb_bitmap>>);
static_assert(std::is_same_v<decltype(ue_pusch_tx_request::transport_block), span<const uint8_t>>);
static_assert(
    std::is_same_v<decltype(ue_pucch_tx_request::harq_ack), static_vector<ue_harq_ack_bit, UE_MAX_HARQ_ACK_BITS>>);
static_assert(std::is_same_v<decltype(ue_pucch_tx_request::sr), std::optional<ue_sr_request>>);
static_assert(std::is_same_v<decltype(ue_sr_request::sr_resource_id), ue_sr_resource_config::resource_id>);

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

TEST(ue_l1_l2_interface_test, optional_dl_harq_metadata_defaults_to_absent)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");

  // HARQ metadata and the resource indicator are opt-in fields.
  EXPECT_FALSE(ue_dl_pdsch_indication{}.harq.has_value());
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
  EXPECT_TRUE(uci.harq_ack.empty());
  EXPECT_EQ(uci.harq_ack.capacity(), 16U);
  EXPECT_FALSE(uci.sr.has_value());
  EXPECT_EQ(ue_cell_dedicated_config{}.dl_data_to_ul_ack.capacity(), 8U);
  EXPECT_EQ(ue_cell_dedicated_config{}.sr_resources.capacity(), 8U);
}

TEST(ue_l1_l2_interface_test, monitored_rntis_preserve_types_for_overlapping_values)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  // TS 38.321, Table 7.1-1 permits the same value in different RNTI categories.
  const ue_monitored_rnti_list rntis{{rnti_t::MIN_RA_RNTI, ue_rnti_type::ra}, {rnti_t::MIN_CRNTI, ue_rnti_type::c}};

  EXPECT_EQ(rntis.capacity(), 8U);
  ASSERT_EQ(rntis.size(), 2U);
  EXPECT_EQ(rntis[0].value, rntis[1].value);
  EXPECT_EQ(rntis[0].type, ue_rnti_type::ra);
  EXPECT_EQ(rntis[1].type, ue_rnti_type::c);
}

TEST(ue_l1_l2_interface_test, dedicated_pucch_keeps_format_configuration_separate)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  ue_cell_dedicated_config config;
  EXPECT_FALSE(config.pucch_format_1.has_value());
  EXPECT_FALSE(config.pucch_format_2.has_value());
  EXPECT_FALSE(config.pucch_format_3.has_value());
  EXPECT_FALSE(config.pucch_format_4.has_value());

  // TS 38.331, Section 6.3.2 carries maxCodeRate in the configuration of each applicable format.
  EXPECT_EQ(config.pucch_format_1.emplace().nof_slots, pucch_repetition_factor::n1);
  config.pucch_format_1->nof_slots           = pucch_repetition_factor::n4;
  config.pucch_format_2.emplace().max_c_rate = max_pucch_code_rate::dot_25;
  config.pucch_format_3.emplace().max_c_rate = max_pucch_code_rate::dot_35;
  config.pucch_format_4.emplace().max_c_rate = max_pucch_code_rate::dot_45;
  EXPECT_EQ(config.pucch_format_1->nof_slots, pucch_repetition_factor::n4);
  EXPECT_EQ(config.pucch_format_1->max_c_rate, max_pucch_code_rate::not_set);
  EXPECT_EQ(config.pucch_format_3->nof_slots, pucch_repetition_factor::n1);
  EXPECT_EQ(config.pucch_format_2->max_c_rate, max_pucch_code_rate::dot_25);
  EXPECT_EQ(config.pucch_format_3->max_c_rate, max_pucch_code_rate::dot_35);
  EXPECT_EQ(config.pucch_format_4->max_c_rate, max_pucch_code_rate::dot_45);
}

TEST(ue_l1_l2_interface_test, dedicated_pdsch_applies_absent_field_defaults)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  ue_cell_dedicated_config config;
  EXPECT_FALSE(config.pdsch.has_value());

  // TS 38.331, Section 6.3.2 requires the allocation type, RBG size and bundling mode.
  const auto& pdsch = config.pdsch.emplace(
      resource_allocation::resource_allocation_type_1, rbg_size::config1, ue_pdsch_config::static_bundling{});
  EXPECT_EQ(pdsch.mcs_table, pdsch_mcs_table::qam64);
  EXPECT_EQ(pdsch.vrb_prb_mapping, vrb_to_prb::mapping_type::non_interleaved);
  EXPECT_EQ(pdsch.aggregation, ue_pdsch_config::aggregation_factor::n1);
  EXPECT_FALSE(pdsch.data_scrambling_id.has_value());
  EXPECT_FALSE(pdsch.dmrs_mapping_type_a.has_value());
  EXPECT_FALSE(pdsch.dmrs_mapping_type_b.has_value());
  EXPECT_TRUE(pdsch.time_domain_allocations.empty());

  const auto* bundling = std::get_if<ue_pdsch_config::static_bundling>(&pdsch.prb_bundle);
  ASSERT_NE(bundling, nullptr);
  EXPECT_EQ(bundling->size, ue_pdsch_config::bundle_size::n2);
  const ue_pdsch_config::dynamic_bundling dynamic_bundling;
  EXPECT_EQ(dynamic_bundling.set1, ue_pdsch_config::dynamic_bundling::set1_size::n2);
  EXPECT_EQ(dynamic_bundling.set2, ue_pdsch_config::bundle_size::n2);

  const ue_pdsch_dmrs_config dmrs;
  EXPECT_EQ(dmrs.type, dmrs_config_type::type1);
  EXPECT_EQ(dmrs.additional_positions, dmrs_additional_positions::pos2);
  EXPECT_EQ(dmrs.max_length, dmrs_max_length::len1);
  EXPECT_FALSE(dmrs.scrambling_id0.has_value());
  EXPECT_FALSE(dmrs.scrambling_id1.has_value());
}

TEST(ue_l1_l2_interface_test, dedicated_pdsch_preserves_nondefault_configuration)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  // TS 38.331, Section 6.3.2 signals these choices in dedicated PDSCH-Config.
  ue_pdsch_config pdsch(resource_allocation::dynamic_switch,
                        rbg_size::config2,
                        ue_pdsch_config::dynamic_bundling{ue_pdsch_config::dynamic_bundling::set1_size::n4_wideband,
                                                          ue_pdsch_config::bundle_size::n4});
  pdsch.mcs_table          = pdsch_mcs_table::qam256;
  pdsch.vrb_prb_mapping    = vrb_to_prb::mapping_type::interleaved_n4;
  pdsch.aggregation        = ue_pdsch_config::aggregation_factor::n2;
  pdsch.data_scrambling_id = 37;
  pdsch.dmrs_mapping_type_a =
      ue_pdsch_dmrs_config{dmrs_config_type::type2, dmrs_additional_positions::pos1, dmrs_max_length::len2, 1234, 4321};
  pdsch.dmrs_mapping_type_b =
      ue_pdsch_dmrs_config{dmrs_config_type::type1, dmrs_additional_positions::pos0, dmrs_max_length::len1, 1234, 4321};
  const pdsch_time_domain_resource_allocation allocation{
      1, sch_mapping_type::typeA, ofdm_symbol_range::start_and_len(2, 10), std::nullopt};
  pdsch.time_domain_allocations.push_back(allocation);

  ue_cell_dedicated_config config;
  config.c_rnti = rnti_t::MIN_CRNTI;
  config.pdsch  = pdsch;

  ASSERT_TRUE(config.pdsch.has_value());
  const auto& snapshot = *config.pdsch;
  EXPECT_EQ(snapshot.resource_alloc, resource_allocation::dynamic_switch);
  EXPECT_EQ(snapshot.rbg_size_config, rbg_size::config2);
  EXPECT_EQ(snapshot.mcs_table, pdsch_mcs_table::qam256);
  EXPECT_EQ(snapshot.vrb_prb_mapping, vrb_to_prb::mapping_type::interleaved_n4);
  EXPECT_EQ(snapshot.aggregation, ue_pdsch_config::aggregation_factor::n2);
  ASSERT_TRUE(snapshot.data_scrambling_id.has_value());
  EXPECT_EQ(snapshot.data_scrambling_id->value(), 37);
  const auto* bundling = std::get_if<ue_pdsch_config::dynamic_bundling>(&snapshot.prb_bundle);
  ASSERT_NE(bundling, nullptr);
  EXPECT_EQ(bundling->set1, ue_pdsch_config::dynamic_bundling::set1_size::n4_wideband);
  EXPECT_EQ(bundling->set2, ue_pdsch_config::bundle_size::n4);
  ASSERT_TRUE(snapshot.dmrs_mapping_type_a.has_value());
  EXPECT_EQ(snapshot.dmrs_mapping_type_a->type, dmrs_config_type::type2);
  EXPECT_EQ(snapshot.dmrs_mapping_type_a->additional_positions, dmrs_additional_positions::pos1);
  EXPECT_EQ(snapshot.dmrs_mapping_type_a->max_length, dmrs_max_length::len2);
  EXPECT_EQ(snapshot.dmrs_mapping_type_a->scrambling_id0, 1234);
  EXPECT_EQ(snapshot.dmrs_mapping_type_a->scrambling_id1, 4321);
  ASSERT_TRUE(snapshot.dmrs_mapping_type_b.has_value());
  EXPECT_EQ(snapshot.dmrs_mapping_type_b->type, dmrs_config_type::type1);
  EXPECT_EQ(snapshot.dmrs_mapping_type_b->additional_positions, dmrs_additional_positions::pos0);
  EXPECT_EQ(snapshot.dmrs_mapping_type_b->max_length, dmrs_max_length::len1);
  EXPECT_EQ(snapshot.dmrs_mapping_type_b->scrambling_id0, 1234);
  EXPECT_EQ(snapshot.dmrs_mapping_type_b->scrambling_id1, 4321);
  ASSERT_EQ(snapshot.time_domain_allocations.size(), 1U);
  EXPECT_EQ(snapshot.time_domain_allocations.front(), allocation);
}

TEST(ue_l1_l2_interface_test, slot_timing_and_command_widths_are_explicit)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  const gateway_stub   gateway;
  const ue_l1_gateway& endpoint = gateway;
  EXPECT_EQ(endpoint.get_timing_info().max_dl_result_delay_slots.value(), 2U);
  EXPECT_EQ(endpoint.get_timing_info().min_tx_lead_slots.value(), 1U);

  // TS 38.321, Sections 6.2.3 and 6.1.3.4 define the RAR and MAC CE field widths.
  EXPECT_EQ(decltype(ue_absolute_timing_advance::command)::max(), 4095U);
  EXPECT_EQ(decltype(ue_relative_timing_advance::command)::max(), 63U);
  EXPECT_EQ(decltype(ue_mib_indication::sfn)::max(), 1023U);
  EXPECT_FALSE(ue_pusch_tx_request{}.is_msg3());
}

TEST(ue_l1_l2_interface_test, mib_preserves_decoded_k_ssb_without_coreset)
{
  OCUDU_TEST_REQUIREMENTS("UE-P1A-01");
  // TS 38.213, Section 4.1 assigns FR1 values above 23 to SSBs without a Type0-PDCCH CORESET.
  static_assert(decltype(ue_mib_indication::k_ssb)::min() == 0);
  static_assert(decltype(ue_mib_indication::k_ssb)::max() == 31);
  ue_mib_indication mib;
  mib.k_ssb = decltype(mib.k_ssb){31};
  EXPECT_EQ(mib.k_ssb.value(), 31);
}
