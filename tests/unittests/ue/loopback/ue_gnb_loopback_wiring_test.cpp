// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"

using namespace ocudu;
using namespace ocudu::oue;

namespace {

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
