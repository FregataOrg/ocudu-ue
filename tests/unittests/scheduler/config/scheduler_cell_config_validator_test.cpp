// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/test_doubles/scheduler/cell_config_builder_profiles.h"
#include "tests/test_doubles/scheduler/scheduler_config_helper.h"
#include "ocudu/ran/band_helper.h"
#include "ocudu/scheduler/config/scheduler_cell_config_validator.h"
#include "ocudu/scheduler/config/scheduler_expert_config_factory.h"
#include "ocudu/scheduler/sched_consts.h"
#include <gtest/gtest.h>

using namespace ocudu;

static error_type<std::string> validate(unsigned max_nof_ue_contexts)
{
  sched_cell_configuration_request_message msg = sched_config_helper::make_default_sched_cell_configuration_request();
  msg.max_nof_ue_contexts                      = max_nof_ue_contexts;
  return config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
}

TEST(scheduler_cell_config_validator_test, default_nof_ue_contexts_is_valid)
{
  ASSERT_TRUE(
      validate(sched_config_helper::make_default_sched_cell_configuration_request().max_nof_ue_contexts).has_value());
}

TEST(scheduler_cell_config_validator_test, nof_ue_contexts_at_cell_limit_is_valid)
{
  ASSERT_TRUE(validate(MAX_NOF_DU_UES_PER_CELL).has_value());
}

TEST(scheduler_cell_config_validator_test, zero_nof_ue_contexts_is_invalid)
{
  ASSERT_FALSE(validate(0).has_value());
}

TEST(scheduler_cell_config_validator_test, nof_ue_contexts_above_cell_limit_is_invalid)
{
  ASSERT_FALSE(validate(MAX_NOF_DU_UES_PER_CELL + 1).has_value());
}

/// Validates a cell with the given number of DL antenna ports and maximum number of DL layers.
static error_type<std::string> validate_dl_layers(unsigned nof_dl_ports, unsigned max_dl_layers)
{
  sched_cell_configuration_request_message msg = sched_config_helper::make_default_sched_cell_configuration_request();
  msg.ran.dl_carrier.nof_ant                   = nof_dl_ports;
  msg.ran.init_bwp.pdsch.max_nof_layers        = max_dl_layers;
  // The CSI report of a multi-port cell does not fit in the default PUCCH resources. Without CSI, only the checks on
  // the layers apply.
  msg.ran.init_bwp.csi.reset();
  return config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
}

TEST(scheduler_cell_config_validator_test, four_dl_layers_is_valid)
{
  const auto result = validate_dl_layers(8, 4);
  ASSERT_TRUE(result.has_value()) << result.error();
}

// A single codeword carries at most four layers, and the scheduler does not transmit a second codeword.
TEST(scheduler_cell_config_validator_test, more_than_four_dl_layers_is_invalid)
{
  const auto result = validate_dl_layers(8, 5);
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("DL layers"), std::string::npos) << result.error();
}

TEST(scheduler_cell_config_validator_test, more_dl_layers_than_dl_antenna_ports_is_invalid)
{
  const auto result = validate_dl_layers(2, 4);
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("DL layers"), std::string::npos) << result.error();
}

TEST(scheduler_cell_config_validator_test, zero_dl_layers_is_invalid)
{
  const auto result = validate_dl_layers(1, 0);
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("DL layers"), std::string::npos) << result.error();
}

TEST(scheduler_cell_config_validator_test, periodic_csi_report_that_does_not_fit_in_the_pucch_is_invalid)
{
  sched_cell_configuration_request_message msg = sched_config_helper::make_default_sched_cell_configuration_request();
  ASSERT_TRUE(msg.ran.init_bwp.csi->csi_report_slot_offset.has_value()) << "This test assumes periodic CSI reports";

  // A PUCCH Format 2 resource of 1 RB, 1 symbol and the lowest code rate carries a single bit.
  msg.ran.init_bwp.pucch.resources.f2_or_f3_or_f4_params =
      pucch_f2_params{.nof_syms      = pucch_f2_params::nof_symbols{1},
                      .max_nof_rbs   = pucch_f2_params::nof_rbs{1},
                      .max_code_rate = max_pucch_code_rate::dot_08};

  auto result = config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("CSI report"), std::string::npos) << result.error();
}

TEST(scheduler_cell_config_validator_test, pdsch_repetition_row_with_k0_above_the_maximum_is_invalid)
{
  sched_cell_configuration_request_message msg = sched_config_helper::make_default_sched_cell_configuration_request();
  const auto& common_list                      = msg.ran.dl_cfg_common.init_dl_bwp.pdsch_common.pdsch_td_alloc_list;
  msg.rrm.pdsch.rep_td_alloc_list.assign(common_list.begin(), common_list.end());
  msg.rrm.pdsch.rep_td_alloc_list.push_back(common_list.front());
  ASSERT_TRUE(config_validators::validate_sched_cell_configuration_request_message(
                  msg, config_helpers::make_default_scheduler_expert_config())
                  .has_value());

  msg.rrm.pdsch.rep_td_alloc_list.back().k0 = SCHEDULER_MAX_K0 + 1;
  const auto result                         = config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("k0"), std::string::npos) << result.error();
}

/// Validates a cell with a Type 2 CG, after \c modify has been applied to its dedicated PDCCH configuration.
template <typename Modifier>
static error_type<std::string> validate_cg_type2(const Modifier& modify)
{
  sched_cell_configuration_request_message msg = sched_config_helper::make_default_sched_cell_configuration_request();
  msg.ran.init_bwp.cg_cfg                      = cg_builder_params{.type = cg_builder_params::cg_type::type2};
  modify(*msg.ran.init_bwp.pdcch_cfg);
  return config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
}

TEST(scheduler_cell_config_validator_test, cg_type2_with_a_ue_specific_dci_f0_1_search_space_is_valid)
{
  const auto result = validate_cg_type2([](pdcch_config&) {});
  ASSERT_TRUE(result.has_value()) << result.error();
}

TEST(scheduler_cell_config_validator_test, cg_type2_without_a_dci_f0_1_search_space_is_invalid)
{
  // The activation DCI is a DCI format 0_1: with only fallback formats monitored, no UE could ever be activated.
  const auto result = validate_cg_type2([](pdcch_config& pdcch_cfg) {
    for (search_space_configuration& ss : pdcch_cfg.search_spaces) {
      if (not ss.is_common_search_space()) {
        ss.set_non_ss0_monitored_dci_formats(search_space_configuration::ue_specific_dci_format::f0_0_and_f1_0);
      }
    }
  });
  ASSERT_FALSE(result.has_value());
  ASSERT_NE(result.error().find("DCI format 0_1"), std::string::npos) << result.error();
}

/// Validates a 30 kHz FDD cell with CORESET#0 index 0 (24 RBs, 2 symbols) and SearchSpace#0 index 5, a row with
/// M = 1/2: SS/PBCH blocks 0 and 1 have their Type0-PDCCH occasions in the same slot, block 1's on symbols 2 and 3.
static error_type<std::string> validate_sib1(uint8_t ssb_bitmap, unsigned sib1_payload_bytes)
{
  cell_config_builder_params params =
      cell_config_builder_profiles::create(duplex_mode::FDD, frequency_range::FR1, bs_channel_bandwidth::MHz20);
  params.scs_common             = subcarrier_spacing::kHz30;
  params.dl_carrier.arfcn_f_ref = 176300;
  params.dl_carrier.band        = band_helper::get_band_from_dl_arfcn(params.dl_carrier.arfcn_f_ref);
  params.cs0_index              = coreset0_index{0};
  params.ss0_index              = 5;
  sched_cell_configuration_request_message msg =
      sched_config_helper::make_default_sched_cell_configuration_request(params);
  // SS/PBCH block positions, most-significant-bit first, L_max = 8.
  msg.ran.ssb_cfg.ssb_beams           = ssb_beam_mapping(ssb_bitmap_t(ssb_bitmap, 8U));
  msg.si_scheduling.sib1_payload_size = units::bytes{sib1_payload_bytes};
  return config_validators::validate_sched_cell_configuration_request_message(
      msg, config_helpers::make_default_scheduler_expert_config());
}

// A SIB1 that fits in a mapping type A allocation may need more PRBs than CORESET#0 has once only the shorter mapping
// type B allocations fit after the Type0-PDCCH occasion. The scheduler would then fail to allocate it in every slot.
TEST(scheduler_cell_config_validator_test, sib1_too_large_for_a_type_B_allocation_in_coreset0_is_invalid)
{
  constexpr unsigned sib1_payload_bytes = 150;
  ASSERT_TRUE(validate_sib1(0b10000000, sib1_payload_bytes).has_value()) << "should fit at SS/PBCH block position 0";
  ASSERT_FALSE(validate_sib1(0b01000000, sib1_payload_bytes).has_value());
}

// The SIB1 PDSCHs of two SS/PBCH blocks whose occasions share a slot are placed side by side within CORESET#0.
TEST(scheduler_cell_config_validator_test, sib1_of_ssbs_sharing_a_slot_must_fit_in_coreset0_together)
{
  ASSERT_TRUE(validate_sib1(0b01000000, 100).has_value()) << "should fit for SS/PBCH block 1 alone";
  ASSERT_FALSE(validate_sib1(0b11000000, 100).has_value());
  ASSERT_TRUE(validate_sib1(0b11000000, 40).has_value());
}
