// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include <array>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace ocudu::oue {
namespace {

using control_event = loopback_bearer_capture::control_event;

const loopback_bearer_config srb1_config{.rb_id     = srb_id_t::srb1,
                                         .mode      = pdcp_rlc_mode::am,
                                         .ciphering = true,
                                         .int_algo  = security::integrity_algorithm::nia2,
                                         .ciph_algo = security::ciphering_algorithm::nea2};

loopback_bearer_config make_drb_config(pdcp_sn_size sn_size, bool integrity_enabled)
{
  return {.rb_id         = drb_id_t::drb1,
          .mode          = pdcp_rlc_mode::um,
          .drb_sn_size   = sn_size,
          .drb_integrity = integrity_enabled,
          .ciphering     = true,
          .int_algo      = security::integrity_algorithm::nia2,
          .ciph_algo     = security::ciphering_algorithm::nea2};
}

std::vector<uint8_t> make_payload(size_t size, uint8_t first_byte)
{
  std::vector<uint8_t> payload(size);
  for (auto& byte : payload) {
    byte = first_byte++;
  }
  return payload;
}

class ue_gnb_loopback_security_test : public ue_gnb_loopback_fixture
{
protected:
  void SetUp() override { OCUDU_TEST_REQUIREMENTS("UE-P0-06"); }

  void set_up_with_reversed_ue_directions(const loopback_bearer_config& bearer)
  {
    auto       ue_pdcp_cfg  = make_ue_pdcp_config(bearer);
    const auto gnb_pdcp_cfg = make_gnb_pdcp_config(bearer);

    ue_pdcp_cfg.tx.direction = pdcp_security_direction::downlink;
    ue_pdcp_cfg.rx.direction = pdcp_security_direction::uplink;

    ASSERT_NO_FATAL_FAILURE(create_and_connect_bearers(bearer, ue_pdcp_cfg, gnb_pdcp_cfg, make_rlc_config(bearer)));
    ASSERT_NO_FATAL_FAILURE(configure_security_both_sides(make_default_security_config(bearer), bearer));
    link.emplace(*ue.rlc, *gnb.rlc, loopback_link_config{});
  }

  void send_sdu_pair(span<const uint8_t> ul_payload, span<const uint8_t> dl_payload)
  {
    auto ul_sdu = byte_buffer::create(ul_payload);
    auto dl_sdu = byte_buffer::create(dl_payload);
    ASSERT_TRUE(ul_sdu.has_value());
    ASSERT_TRUE(dl_sdu.has_value());
    send_ul_sdu(std::move(ul_sdu.value()));
    send_dl_sdu(std::move(dl_sdu.value()));
  }

  void expect_intact_sdu_exchange(bool integrity_enabled)
  {
    constexpr std::array<size_t, 10> sizes = {4, 7, 15, 16, 17, 32, 128, 256, 768, 1200};
    for (size_t i = 0; i != sizes.size(); ++i) {
      SCOPED_TRACE(i);
      const auto ul_payload = make_payload(sizes[i], static_cast<uint8_t>(i));
      const auto dl_payload = make_payload(sizes[i], static_cast<uint8_t>(0x80 + i));
      ASSERT_NO_FATAL_FAILURE(send_sdu_pair(ul_payload, dl_payload));
      // The second tick lets uplink carry the RLC AM status for the preceding downlink.
      advance_ms(2);

      ASSERT_EQ(received_ul_sdus().size(), i + 1);
      ASSERT_EQ(received_dl_sdus().size(), i + 1);
      EXPECT_EQ(received_ul_sdus().back().sdu, span<const uint8_t>(ul_payload));
      EXPECT_EQ(received_dl_sdus().back().sdu, span<const uint8_t>(dl_payload));
      EXPECT_EQ(received_ul_sdus().back().integrity_verified, integrity_enabled);
      EXPECT_EQ(received_dl_sdus().back().integrity_verified, integrity_enabled);
    }
    EXPECT_TRUE(gnb.capture.control_events.empty());
    EXPECT_TRUE(ue.capture.control_events.empty());
  }
};

TEST_F(ue_gnb_loopback_security_test, transfers_ciphered_and_integrity_protected_srb1_in_both_directions)
{
  // TS 38.323, Sections 5.8 and 5.9, specify PDCP ciphering and integrity protection for SRB data.
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(srb1_config));
  ASSERT_NO_FATAL_FAILURE(expect_intact_sdu_exchange(true));
}

using drb_params = std::tuple<pdcp_sn_size, bool>;

class ue_gnb_loopback_drb_security_test : public ue_gnb_loopback_security_test,
                                          public ::testing::WithParamInterface<drb_params>
{};

TEST_P(ue_gnb_loopback_drb_security_test, transfers_ciphered_drb_in_both_directions)
{
  // TS 38.323, Section 5.9, applies integrity protection to DRBs when configured.
  const auto [sn_size, integrity_enabled] = GetParam();
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(make_drb_config(sn_size, integrity_enabled)));
  ASSERT_NO_FATAL_FAILURE(expect_intact_sdu_exchange(integrity_enabled));
}

INSTANTIATE_TEST_SUITE_P(sn_size_and_integrity,
                         ue_gnb_loopback_drb_security_test,
                         ::testing::Combine(::testing::Values(pdcp_sn_size::size12bits, pdcp_sn_size::size18bits),
                                            ::testing::Bool()),
                         [](const ::testing::TestParamInfo<drb_params>& param_info) {
                           const auto sn_size           = std::get<pdcp_sn_size>(param_info.param);
                           const bool integrity_enabled = std::get<bool>(param_info.param);
                           return std::string(sn_size == pdcp_sn_size::size12bits ? "Sn12" : "Sn18") +
                                  (integrity_enabled ? "IntegrityOn" : "IntegrityOff");
                         });

TEST_F(ue_gnb_loopback_security_test, reversed_ue_directions_cause_integrity_failures_on_both_srb1_receivers)
{
  // TS 33.501, Sections D.2.1.1 and D.3.1.1, use the transmission direction in ciphering and integrity protection.
  ASSERT_NO_FATAL_FAILURE(set_up_with_reversed_ue_directions(srb1_config));
  ASSERT_NO_FATAL_FAILURE(send_sdu_pair(make_payload(32, 0x00), make_payload(32, 0x80)));
  advance_ms(2);

  const std::vector<control_event> expected_events{control_event::pdcp_integrity_failure};
  EXPECT_EQ(gnb.capture.control_events, expected_events);
  EXPECT_EQ(ue.capture.control_events, expected_events);
  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());
}

TEST_F(ue_gnb_loopback_security_test, reversed_ue_directions_corrupt_ciphered_drb_payloads_in_both_directions)
{
  // TS 33.501, Sections D.2.1.1 and D.2.1.3, define the direction input to 128-NEA2.
  ASSERT_NO_FATAL_FAILURE(set_up_with_reversed_ue_directions(make_drb_config(pdcp_sn_size::size12bits, false)));
  const auto ul_payload = make_payload(32, 0x00);
  const auto dl_payload = make_payload(32, 0x80);
  ASSERT_NO_FATAL_FAILURE(send_sdu_pair(ul_payload, dl_payload));
  advance_ms(1);

  ASSERT_EQ(received_ul_sdus().size(), 1U);
  ASSERT_EQ(received_dl_sdus().size(), 1U);
  EXPECT_EQ(received_ul_sdus().front().sdu.length(), ul_payload.size());
  EXPECT_EQ(received_dl_sdus().front().sdu.length(), dl_payload.size());
  EXPECT_NE(received_ul_sdus().front().sdu, span<const uint8_t>(ul_payload));
  EXPECT_NE(received_dl_sdus().front().sdu, span<const uint8_t>(dl_payload));
  EXPECT_FALSE(received_ul_sdus().front().integrity_verified);
  EXPECT_FALSE(received_dl_sdus().front().integrity_verified);
  EXPECT_TRUE(gnb.capture.control_events.empty());
  EXPECT_TRUE(ue.capture.control_events.empty());
}

} // namespace
} // namespace ocudu::oue
