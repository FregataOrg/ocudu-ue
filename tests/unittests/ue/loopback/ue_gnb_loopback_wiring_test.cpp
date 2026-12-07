// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"

using namespace ocudu;
using namespace ocudu::oue;

namespace {

TEST_F(ue_gnb_loopback_fixture, default_link_config_has_constant_seed)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-04");
  constexpr loopback_link_config config{};
  EXPECT_EQ(config.loss_seed, 0U);
}

TEST_F(ue_gnb_loopback_fixture, rejects_invalid_rlc_modes_before_creating_bearers)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-04");
  const loopback_bearer_config bearer{.rb_id = drb_id_t::drb1, .mode = pdcp_rlc_mode::um};
  auto                         rlc_cfg      = make_rlc_config(bearer);
  const auto                   ue_pdcp_cfg  = make_ue_pdcp_config(bearer);
  const auto                   gnb_pdcp_cfg = make_gnb_pdcp_config(bearer);

  for (auto mode : {rlc_mode::tm, rlc_mode::um_unidir_ul, rlc_mode::um_unidir_dl, rlc_mode::am}) {
    SCOPED_TRACE(static_cast<unsigned>(mode));
    rlc_cfg.mode = mode;
    ASSERT_FALSE(ue_gnb_loopback::create_and_connect_bearers(bearer, ue_pdcp_cfg, gnb_pdcp_cfg, rlc_cfg));
  }

  rlc_cfg.mode         = rlc_mode::um_bidir;
  auto am_pdcp_cfg     = ue_pdcp_cfg;
  am_pdcp_cfg.rlc_mode = pdcp_rlc_mode::am;
  EXPECT_FALSE(ue_gnb_loopback::create_and_connect_bearers(bearer, am_pdcp_cfg, gnb_pdcp_cfg, rlc_cfg));
  EXPECT_FALSE(ue_gnb_loopback::create_and_connect_bearers(bearer, ue_pdcp_cfg, am_pdcp_cfg, rlc_cfg));

  EXPECT_EQ(ue.rlc, nullptr);
  EXPECT_EQ(ue.pdcp, nullptr);
  EXPECT_EQ(gnb.rlc, nullptr);
  EXPECT_EQ(gnb.pdcp, nullptr);
  flush_recyclers();
}

struct wiring_test_params {
  const char*            name;
  loopback_bearer_config bearer;
  pdcp_sn_size           expected_sn_size;
};

class ue_gnb_loopback_wiring_test : public ue_gnb_loopback_fixture,
                                    public ::testing::WithParamInterface<wiring_test_params>
{
protected:
  void SetUp() override { set_up_bearers(GetParam().bearer); }

  void TearDown() override
  {
    ue_gnb_loopback_fixture::TearDown();
    EXPECT_TRUE(ue.capture.control_events.empty());
    EXPECT_TRUE(gnb.capture.control_events.empty());
  }
};

TEST_P(ue_gnb_loopback_wiring_test, constructs_and_drains_both_endpoints)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-04");
  advance_ms(1);
  EXPECT_TRUE(workers_idle());

  for (auto* endpoint : {&ue, &gnb}) {
    SCOPED_TRACE(endpoint == &ue ? "UE" : "gNB");
    ASSERT_NE(endpoint->rlc, nullptr);
    ASSERT_NE(endpoint->pdcp, nullptr);
    ASSERT_NE(endpoint->rlc->get_tx_upper_layer_data_interface(), nullptr);
    ASSERT_NE(endpoint->rlc->get_tx_lower_layer_interface(), nullptr);
    ASSERT_NE(endpoint->rlc->get_rx_lower_layer_interface(), nullptr);
    EXPECT_EQ(endpoint->rlc->get_tx_lower_layer_interface()->get_buffer_state().pending_bytes, 0U);
    EXPECT_EQ(endpoint->pdcp->get_tx_upper_control_interface().get_sn_size(), GetParam().expected_sn_size);
    EXPECT_EQ(endpoint->pdcp->get_rx_upper_control_interface().get_sn_size(), GetParam().expected_sn_size);
    EXPECT_TRUE(endpoint->capture.received_sdus.empty());
    EXPECT_TRUE(endpoint->capture.control_events.empty());
  }
}

INSTANTIATE_TEST_SUITE_P(
    bearer_modes,
    ue_gnb_loopback_wiring_test,
    ::testing::Values(
        wiring_test_params{"srb_am", {.rb_id = srb_id_t::srb1, .mode = pdcp_rlc_mode::am}, pdcp_sn_size::size12bits},
        wiring_test_params{
            "drb_am",
            {.rb_id = drb_id_t::drb1, .mode = pdcp_rlc_mode::am, .drb_sn_size = pdcp_sn_size::size18bits},
            pdcp_sn_size::size18bits},
        wiring_test_params{"drb_um",
                           {.rb_id         = drb_id_t::drb1,
                            .mode          = pdcp_rlc_mode::um,
                            .drb_sn_size   = pdcp_sn_size::size12bits,
                            .drb_integrity = false,
                            .ciphering     = false},
                           pdcp_sn_size::size12bits}),
    [](const ::testing::TestParamInfo<wiring_test_params>& param_info) { return param_info.param.name; });

} // namespace
