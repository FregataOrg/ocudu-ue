// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/pdcp/pdcp_pdu_generator.h"
#include "ue_gnb_loopback_fixture.h"
#include "ocudu/security/security_engine_factory.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace ocudu::oue {
namespace {

using control_event = loopback_bearer_capture::control_event;

enum class pdcp_field { header, payload, mac_i };

const loopback_bearer_config srb1_config{.rb_id     = srb_id_t::srb1,
                                         .mode      = pdcp_rlc_mode::am,
                                         .ciphering = true,
                                         .int_algo  = security::integrity_algorithm::nia2,
                                         .ciph_algo = security::ciphering_algorithm::nea2};
const loopback_bearer_config drb_config{.rb_id         = drb_id_t::drb1,
                                        .mode          = pdcp_rlc_mode::um,
                                        .drb_sn_size   = pdcp_sn_size::size12bits,
                                        .drb_integrity = true,
                                        .ciphering     = true,
                                        .int_algo      = security::integrity_algorithm::nia2,
                                        .ciph_algo     = security::ciphering_algorithm::nea2};

constexpr unsigned pdcp_header_size = 2;
constexpr uint8_t  flipped_bit      = 0x01;

constexpr std::array<uint8_t, 16> payload =
    {0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x3b, 0x3c, 0x3d, 0x3e, 0x3f};
constexpr std::array<uint8_t, 8> next_payload = {0x60, 0x61, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67};

const char* direction_name(link_direction dir)
{
  return dir == link_direction::ul ? "UL" : "DL";
}

class loopback_tamper_fixture : public ue_gnb_loopback_fixture
{
protected:
  loopback_bearer& receiver(link_direction dir) { return dir == link_direction::ul ? gnb : ue; }

  void send_sdu(link_direction dir, span<const uint8_t> bytes)
  {
    auto sdu = byte_buffer::create(bytes);
    ASSERT_TRUE(sdu.has_value());
    if (dir == link_direction::ul) {
      send_ul_sdu(std::move(sdu.value()));
    } else {
      send_dl_sdu(std::move(sdu.value()));
    }
  }

  void send_tampered_sdu(link_direction dir, const loopback_bearer_config& bearer, pdcp_field field)
  {
    const bool is_am = bearer.mode == pdcp_rlc_mode::am;
    // TS 38.322, Sections 6.2.2.3 and 6.2.2.4. The grant fits one complete UMD or 12-bit AMD PDU.
    const size_t rlc_header_size = is_am ? 2 : 1;
    // TS 38.323, Sections 6.2.2.1, 6.2.2.2 and 6.3.4. Both bearers use a 12-bit PDCP SN.
    const size_t mac_i_size = (bearer.rb_id.is_srb() || bearer.drb_integrity) ? security::sec_mac_len : 0;
    unsigned     mutations  = 0;
    ASSERT_NO_FATAL_FAILURE(send_sdu(dir, payload));
    link->set_pdu_mutator(dir, [&](span<uint8_t> pdu) {
      ASSERT_FALSE(pdu.empty());
      if (is_am) {
        if ((pdu[0] & 0x80U) == 0) {
          return;
        }
        ASSERT_EQ(pdu[0] & 0x30U, 0U) << "Expected an unsegmented AMD PDU";
      } else {
        ASSERT_EQ(pdu[0] & 0xc0U, 0U) << "Expected an unsegmented UMD PDU";
      }
      ASSERT_EQ(pdu.size(), rlc_header_size + pdcp_header_size + payload.size() + mac_i_size);
      ASSERT_EQ(mutations, 0U);

      // TS 38.323, Section 5.8. Check the outbound PDU before changing it.
      EXPECT_TRUE(std::search(pdu.begin(), pdu.end(), payload.begin(), payload.end()) == pdu.end());

      switch (field) {
        case pdcp_field::header:
          // Flip SN 0 to 1 to keep the PDU in-window and preserve the data/control and reserved bits.
          pdu[rlc_header_size + pdcp_header_size - 1] ^= flipped_bit;
          break;
        case pdcp_field::payload:
          pdu[rlc_header_size + pdcp_header_size] ^= flipped_bit;
          break;
        case pdcp_field::mac_i:
          ASSERT_EQ(mac_i_size, security::sec_mac_len);
          pdu[pdu.size() - mac_i_size] ^= flipped_bit;
          break;
      }
      ++mutations;
    });
    advance_ms(1);
    link->set_pdu_mutator(dir, {});
    ASSERT_EQ(mutations, 1U);
  }

  void expect_integrity_failure_and_recovery(link_direction dir, const loopback_bearer_config& bearer, pdcp_field field)
  {
    // Use a finite t-Reordering on both test receivers so expiry releases the SDU after the missing COUNT.
    constexpr auto reordering_timer = pdcp_t_reordering::ms5;
    auto           ue_pdcp_config   = make_ue_pdcp_config(bearer);
    auto           gnb_pdcp_config  = make_gnb_pdcp_config(bearer);
    ue_pdcp_config.rx.t_reordering  = reordering_timer;
    gnb_pdcp_config.rx.t_reordering = reordering_timer;
    const auto rlc_config           = make_rlc_config(bearer);
    ASSERT_NO_FATAL_FAILURE(create_and_connect_bearers(bearer, ue_pdcp_config, gnb_pdcp_config, rlc_config));
    ASSERT_NO_FATAL_FAILURE(configure_security_both_sides(make_default_security_config(bearer), bearer));
    link.emplace(*ue.rlc, *gnb.rlc, loopback_link_config{});

    const auto&                      capture = receiver(dir).capture;
    const std::vector<control_event> expected_events{control_event::pdcp_integrity_failure};
    // TS 38.323, Sections 5.9 and 5.2.2.1. Integrity failure signals upper layers and leaves a COUNT gap.
    ASSERT_NO_FATAL_FAILURE(send_tampered_sdu(dir, bearer, field));
    EXPECT_EQ(capture.control_events, expected_events);
    EXPECT_TRUE(capture.received_sdus.empty());

    ASSERT_NO_FATAL_FAILURE(send_sdu(dir, next_payload));
    advance_ms(1);
    EXPECT_TRUE(capture.received_sdus.empty());

    // TS 38.323, Section 5.2.2.2. Expiry releases the buffered SDU across the gap.
    advance_ms(std::chrono::milliseconds{to_underlying(reordering_timer)});
    ASSERT_EQ(capture.received_sdus.size(), 1U);
    EXPECT_EQ(capture.received_sdus.front().sdu, span<const uint8_t>(next_payload));
    EXPECT_TRUE(capture.received_sdus.front().integrity_verified);
    EXPECT_EQ(capture.control_events, expected_events);
  }
};

using tamper_params = std::tuple<link_direction, pdcp_field>;

std::string tamper_case_name(const ::testing::TestParamInfo<tamper_params>& param_info)
{
  constexpr std::array field_names{"Header", "Payload", "MacI"};
  const auto [dir, field] = param_info.param;
  return std::string(direction_name(dir)) + field_names[to_underlying(field)];
}

class ue_gnb_loopback_protected_tamper_test : public loopback_tamper_fixture,
                                              public ::testing::WithParamInterface<tamper_params>
{};

TEST_P(ue_gnb_loopback_protected_tamper_test, rejects_tampered_srb1_and_delivers_follow_up)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-10");
  const auto [dir, field] = GetParam();
  ASSERT_NO_FATAL_FAILURE(expect_integrity_failure_and_recovery(dir, srb1_config, field));
}

TEST_P(ue_gnb_loopback_protected_tamper_test, rejects_tampered_integrity_protected_drb_and_delivers_follow_up)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-10");
  const auto [dir, field] = GetParam();
  ASSERT_NO_FATAL_FAILURE(expect_integrity_failure_and_recovery(dir, drb_config, field));
}

INSTANTIATE_TEST_SUITE_P(
    direction_and_field,
    ue_gnb_loopback_protected_tamper_test,
    ::testing::Combine(::testing::Values(link_direction::ul, link_direction::dl),
                       ::testing::Values(pdcp_field::header, pdcp_field::payload, pdcp_field::mac_i)),
    tamper_case_name);

class ue_gnb_loopback_tamper_test : public loopback_tamper_fixture, public ::testing::WithParamInterface<link_direction>
{};

TEST_P(ue_gnb_loopback_tamper_test, delivers_corrupted_payload_when_drb_integrity_is_disabled)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-10");
  const auto dir       = GetParam();
  auto       bearer    = drb_config;
  bearer.drb_integrity = false;
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer));

  // TS 38.323, Section 5.9. Ciphering alone leaves the DRB payload alteration undetected.
  ASSERT_NO_FATAL_FAILURE(send_tampered_sdu(dir, bearer, pdcp_field::payload));
  const auto& capture = receiver(dir).capture;
  ASSERT_EQ(capture.received_sdus.size(), 1U);
  EXPECT_FALSE(capture.received_sdus.front().integrity_verified);
  EXPECT_TRUE(capture.control_events.empty());
  auto corrupted_payload = payload;
  corrupted_payload.front() ^= flipped_bit;
  EXPECT_EQ(capture.received_sdus.front().sdu, span<const uint8_t>(corrupted_payload));
}

TEST_P(ue_gnb_loopback_tamper_test, silently_discards_stale_count_and_delivers_next_in_window_sdu)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-10");
  const auto dir = GetParam();
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(drb_config));
  auto& rx = receiver(dir);

  ASSERT_NO_FATAL_FAILURE(send_sdu(dir, payload));
  advance_ms(1);
  ASSERT_EQ(rx.capture.received_sdus.size(), 1U);
  EXPECT_EQ(rx.capture.received_sdus.front().sdu, span<const uint8_t>(payload));
  EXPECT_TRUE(rx.capture.received_sdus.front().integrity_verified);
  ASSERT_TRUE(rx.capture.control_events.empty());

  // TS 38.323, Section 5.2.2.1. Security checks precede the discard of COUNT 0 below RX_DELIV (1).
  constexpr uint32_t stale_count = 0;
  auto pdu = test_helpers::create_pdcp_pdu(drb_config.drb_sn_size, false, stale_count, pdcp_header_size + 1, 0xf0);
  auto tx_security =
      create_security_engine_tx({.sec_cfg   = make_default_security_config(drb_config),
                                 .bearer_id = static_cast<uint8_t>(to_underlying(drb_config.rb_id.get_drb_id()) - 1),
                                 .direction = dir == link_direction::ul ? security::security_direction::uplink
                                                                        : security::security_direction::downlink,
                                 .integrity_enabled = security::integrity_enabled::on,
                                 .ciphering_enabled = security::ciphering_enabled::on});
  ASSERT_NE(tx_security, nullptr);
  ASSERT_EQ(tx_security->encrypt_and_protect_integrity(pdu, pdcp_header_size, stale_count),
            security::security_status::success);
  auto pdu_chain = byte_buffer_chain::create(std::move(pdu));
  ASSERT_TRUE(pdu_chain.has_value());
  rx.pdcp->get_rx_lower_interface().handle_pdu(std::move(pdu_chain.value()));
  run_pending();

  EXPECT_EQ(rx.capture.received_sdus.size(), 1U);
  EXPECT_TRUE(rx.capture.control_events.empty());

  ASSERT_NO_FATAL_FAILURE(send_sdu(dir, next_payload));
  advance_ms(1);
  ASSERT_EQ(rx.capture.received_sdus.size(), 2U);
  EXPECT_EQ(rx.capture.received_sdus.back().sdu, span<const uint8_t>(next_payload));
  EXPECT_TRUE(rx.capture.received_sdus.back().integrity_verified);
  EXPECT_TRUE(rx.capture.control_events.empty());
}

INSTANTIATE_TEST_SUITE_P(direction,
                         ue_gnb_loopback_tamper_test,
                         ::testing::Values(link_direction::ul, link_direction::dl),
                         [](const ::testing::TestParamInfo<link_direction>& param_info) {
                           return direction_name(param_info.param);
                         });

} // namespace
} // namespace ocudu::oue
