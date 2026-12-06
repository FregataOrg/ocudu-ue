// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include <array>
#include <chrono>
#include <random>
#include <utility>
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

constexpr std::array<uint8_t, 4>        ul_payload = {0x00, 0x12, 0xff, 0x34};
constexpr std::array<uint8_t, 4>        dl_payload = {0x56, 0xff, 0x78, 0x00};
constexpr std::array<link_direction, 2> directions = {link_direction::ul, link_direction::dl};
// A complete UMD PDU carries a one-byte RLC header and a two-byte PDCP header.
constexpr size_t full_um_pdu_size = ul_payload.size() + 3;

class LoopbackLinkTest : public ue_gnb_loopback_fixture
{
protected:
  static loopback_bearer_config unprotected_drb(pdcp_rlc_mode mode)
  {
    return {.rb_id = drb_id_t::drb1, .mode = mode, .drb_integrity = false, .ciphering = false};
  }

  void send_sdus(span<const uint8_t> uplink, span<const uint8_t> downlink)
  {
    auto ul_sdu = byte_buffer::create(uplink);
    auto dl_sdu = byte_buffer::create(downlink);
    ASSERT_TRUE(ul_sdu.has_value());
    ASSERT_TRUE(dl_sdu.has_value());
    send_ul_sdu(std::move(ul_sdu.value()));
    send_dl_sdu(std::move(dl_sdu.value()));
  }

  void expect_received_sdus(span<const uint8_t> uplink, span<const uint8_t> downlink)
  {
    ASSERT_EQ(received_ul_sdus().size(), 1U);
    ASSERT_EQ(received_dl_sdus().size(), 1U);
    EXPECT_EQ(received_ul_sdus().front().sdu, uplink);
    EXPECT_EQ(received_dl_sdus().front().sdu, downlink);
    EXPECT_FALSE(received_ul_sdus().front().integrity_verified);
    EXPECT_FALSE(received_dl_sdus().front().integrity_verified);
  }

  void TearDown() override
  {
    ue_gnb_loopback_fixture::TearDown();
    EXPECT_TRUE(ue.capture.control_events.empty());
    EXPECT_TRUE(gnb.capture.control_events.empty());
  }
};

TEST_F(LoopbackLinkTest, transfers_unprotected_drb_um_sdus_in_both_directions)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(unprotected_drb(pdcp_rlc_mode::um)));
  ASSERT_NO_FATAL_FAILURE(send_sdus(ul_payload, dl_payload));

  run_pending();
  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());
  advance_ms(1);
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(ul_payload, dl_payload));
  for (link_direction dir : directions) {
    EXPECT_EQ(link->delivered_pdus(dir), 1U);
    EXPECT_EQ(link->dropped_pdus(dir), 0U);
    EXPECT_EQ(link->dropped_bytes(dir), 0U);
  }
}

TEST_F(LoopbackLinkTest, transfers_unprotected_drb_am_sdus_and_status_pdus_in_both_directions)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(unprotected_drb(pdcp_rlc_mode::am)));
  ASSERT_NO_FATAL_FAILURE(send_sdus(ul_payload, dl_payload));

  advance_ms(1);
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(ul_payload, dl_payload));
  advance_ms(1);
  // Each direction carries one AMD PDU and one STATUS PDU, as per TS 38.322, Section 5.3.4.
  for (link_direction dir : directions) {
    EXPECT_EQ(link->delivered_pdus(dir), 2U);
    EXPECT_EQ(link->dropped_pdus(dir), 0U);
    EXPECT_EQ(link->dropped_bytes(dir), 0U);
  }
}

TEST_F(LoopbackLinkTest, drops_um_pdus_across_both_directions_and_delivers_later_sdus)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  const auto bearer = unprotected_drb(pdcp_rlc_mode::um);
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer, {.per_tick_budget_bytes = full_um_pdu_size}));
  for (link_direction dir : directions) {
    link->drop_next(dir, 1);
  }
  ASSERT_NO_FATAL_FAILURE(send_sdus(ul_payload, dl_payload));
  ASSERT_NO_FATAL_FAILURE(send_sdus(dl_payload, ul_payload));
  advance_ms(1);

  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());
  for (link_direction dir : directions) {
    EXPECT_EQ(link->dropped_pdus(dir), 1U);
    EXPECT_EQ(link->delivered_pdus(dir), 0U);
    EXPECT_EQ(link->dropped_bytes(dir), full_um_pdu_size);
    EXPECT_EQ(link->delivered_bytes(dir), 0U);
  }

  advance_ms(1);
  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());

  // PDCP releases the later SDU on t-Reordering expiry, as per TS 38.323, Section 5.2.2.2.
  advance_ms(std::chrono::milliseconds{static_cast<unsigned>(bearer.t_reordering)});
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(dl_payload, ul_payload));
  for (link_direction dir : directions) {
    EXPECT_EQ(link->dropped_pdus(dir), 1U);
    EXPECT_EQ(link->delivered_pdus(dir), 1U);
    EXPECT_EQ(link->delivered_bytes(dir), link->dropped_bytes(dir));
  }

  link->reset_counters();
  for (link_direction dir : directions) {
    EXPECT_EQ(link->dropped_pdus(dir), 0U);
    EXPECT_EQ(link->delivered_pdus(dir), 0U);
    EXPECT_EQ(link->dropped_bytes(dir), 0U);
    EXPECT_EQ(link->delivered_bytes(dir), 0U);
  }
}

TEST_F(LoopbackLinkTest, recovers_dropped_am_pdus_in_both_directions_after_poll_retransmit)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  const auto bearer = unprotected_drb(pdcp_rlc_mode::am);
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer));
  const std::chrono::milliseconds poll_retransmit{make_rlc_config(bearer).am.tx.t_poll_retx};
  for (link_direction dir : directions) {
    link->drop_next(dir, 1);
  }
  ASSERT_NO_FATAL_FAILURE(send_sdus(ul_payload, dl_payload));
  advance_ms(1);

  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());
  for (link_direction dir : directions) {
    EXPECT_EQ(link->dropped_pdus(dir), 1U);
    EXPECT_EQ(link->delivered_pdus(dir), 0U);
  }

  advance_ms(poll_retransmit - std::chrono::milliseconds{1});
  EXPECT_TRUE(received_ul_sdus().empty());
  EXPECT_TRUE(received_dl_sdus().empty());

  // t-PollRetransmit schedules the unacknowledged AMD PDU, as per TS 38.322, Section 5.3.3.4.
  advance_ms(1);
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(ul_payload, dl_payload));
  advance_ms(poll_retransmit);
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(ul_payload, dl_payload));
  for (link_direction dir : directions) {
    EXPECT_EQ(link->dropped_pdus(dir), 1U);
    EXPECT_EQ(link->delivered_pdus(dir), 2U);
  }
}

TEST_F(LoopbackLinkTest, limits_bytes_per_direction_on_each_tick)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  constexpr std::array payloads = {ul_payload, dl_payload, std::array<uint8_t, 4>{0x90, 0xab, 0x00, 0xcd}};
  ASSERT_NO_FATAL_FAILURE(
      set_up_bearers(unprotected_drb(pdcp_rlc_mode::um), {.per_tick_budget_bytes = full_um_pdu_size + 1}));
  for (size_t i = 0; i != payloads.size(); ++i) {
    ASSERT_NO_FATAL_FAILURE(send_sdus(payloads[i], payloads[payloads.size() - 1 - i]));
  }

  for (size_t i = 0; i != payloads.size(); ++i) {
    SCOPED_TRACE(i);
    advance_ms(1);
    ASSERT_EQ(received_ul_sdus().size(), i + 1);
    ASSERT_EQ(received_dl_sdus().size(), i + 1);
    EXPECT_EQ(received_ul_sdus().back().sdu, payloads[i]);
    EXPECT_EQ(received_dl_sdus().back().sdu, payloads[payloads.size() - 1 - i]);
    for (link_direction dir : directions) {
      EXPECT_EQ(link->delivered_pdus(dir), i + 1);
      EXPECT_EQ(link->delivered_bytes(dir), (i + 1) * full_um_pdu_size);
      EXPECT_EQ(link->dropped_pdus(dir), 0U);
    }
  }
}

TEST_F(LoopbackLinkTest, reassembles_sdus_segmented_to_fit_the_grant)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(unprotected_drb(pdcp_rlc_mode::um), {.grant_size_bytes = 5}));
  ASSERT_NO_FATAL_FAILURE(send_sdus(ul_payload, dl_payload));

  // RLC segments an SDU to fit the grant, as per TS 38.322, Section 5.2.2.1.1.
  advance_ms(1);
  ASSERT_NO_FATAL_FAILURE(expect_received_sdus(ul_payload, dl_payload));
  for (link_direction dir : directions) {
    EXPECT_EQ(link->delivered_pdus(dir), 2U);
    EXPECT_EQ(link->dropped_pdus(dir), 0U);
  }
}

TEST_F(LoopbackLinkTest, reproduces_seeded_loss_and_delivers_surviving_sdus)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-05");
  constexpr uint32_t seed         = 451;
  constexpr double   rate         = 0.5;
  constexpr uint8_t  nof_payloads = 24;
  const auto         bearer       = unprotected_drb(pdcp_rlc_mode::um);
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer, {.loss_seed = seed}));
  link->set_loss_rate(link_direction::ul, rate);

  std::mt19937                expected_rng(seed);
  std::bernoulli_distribution expected_drop(rate);
  std::vector<uint8_t>        delivered_ids;
  for (uint8_t id = 0; id != nof_payloads; ++id) {
    SCOPED_TRACE(static_cast<unsigned>(id));
    const std::array<uint8_t, 2> payload = {id, 0xff};
    auto                         sdu     = byte_buffer::create(payload);
    ASSERT_TRUE(sdu.has_value());
    send_ul_sdu(std::move(sdu.value()));
    if (!expected_drop(expected_rng)) {
      delivered_ids.push_back(id);
    }
    advance_ms(1);
    EXPECT_EQ(link->delivered_pdus(link_direction::ul), delivered_ids.size());
    EXPECT_EQ(link->dropped_pdus(link_direction::ul), id + 1U - delivered_ids.size());
  }

  ASSERT_FALSE(delivered_ids.empty());
  EXPECT_LT(delivered_ids.size(), nof_payloads);
  EXPECT_EQ(link->dropped_pdus(link_direction::dl), 0U);
  EXPECT_EQ(link->delivered_pdus(link_direction::dl), 0U);

  advance_ms(2 * std::chrono::milliseconds{static_cast<unsigned>(bearer.t_reordering)});
  ASSERT_EQ(received_ul_sdus().size(), delivered_ids.size());
  for (size_t i = 0; i != delivered_ids.size(); ++i) {
    const std::array<uint8_t, 2> expected_payload = {delivered_ids[i], 0xff};
    EXPECT_EQ(received_ul_sdus()[i].sdu, expected_payload);
  }
}

} // namespace
