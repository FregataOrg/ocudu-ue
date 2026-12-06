// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <utility>

using namespace ocudu;
using namespace ocudu::oue;
using namespace std::chrono_literals;

namespace {

constexpr std::array<uint8_t, 4> payload = {0x12, 0x00, 0xff, 0x34};

const loopback_bearer_config am_bearer = {.rb_id         = drb_id_t::drb1,
                                          .mode          = pdcp_rlc_mode::am,
                                          .drb_integrity = false,
                                          .ciphering     = false,
                                          .discard_timer = pdcp_discard_timer::infinity};

class UeGnbLoopbackRlcAmTest : public ue_gnb_loopback_fixture
{
protected:
  void send_sdu(link_direction direction, span<const uint8_t> bytes)
  {
    auto sdu = byte_buffer::create(bytes);
    ASSERT_TRUE(sdu.has_value());
    if (direction == link_direction::ul) {
      send_ul_sdu(std::move(sdu.value()));
    } else {
      send_dl_sdu(std::move(sdu.value()));
    }
  }

  void expect_no_control_events() const
  {
    EXPECT_TRUE(ue.capture.control_events.empty());
    EXPECT_TRUE(gnb.capture.control_events.empty());
  }
};

TEST_F(UeGnbLoopbackRlcAmTest, recovers_first_uplink_data_pdu_after_poll_expiry)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-07");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(am_bearer));
  const std::chrono::milliseconds poll_retransmit{make_rlc_config(am_bearer).am.tx.t_poll_retx};

  ASSERT_NO_FATAL_FAILURE(send_sdu(link_direction::ul, payload));
  link->drop_next(link_direction::ul, 1);
  advance_ms(1ms);
  ASSERT_EQ(link->dropped_pdus(link_direction::ul), 1U);
  EXPECT_TRUE(received_ul_sdus().empty());

  advance_ms(poll_retransmit - 1ms);
  EXPECT_TRUE(received_ul_sdus().empty());

  // Poll expiry retries the unacknowledged SDU as per TS 38.322, Section 5.3.3.4.
  advance_ms(2ms);
  ASSERT_EQ(received_ul_sdus().size(), 1U);
  EXPECT_EQ(received_ul_sdus().front().sdu, payload);
  // The gNB sends only STATUS PDUs because it has no downlink SDUs to transmit.
  EXPECT_GE(link->delivered_pdus(link_direction::dl), 1U);
  EXPECT_TRUE(received_dl_sdus().empty());
  expect_no_control_events();
}

TEST_F(UeGnbLoopbackRlcAmTest, delivers_all_sdus_in_order_with_seeded_bidirectional_loss)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-07");
  constexpr unsigned nof_sdus = 200;
  // Keep the PDCP reordering timer beyond the test's deadline so RLC can recover gaps.
  auto transfer_bearer          = am_bearer;
  transfer_bearer.t_reordering  = pdcp_t_reordering::ms1000;
  auto rlc_cfg                  = make_rlc_config(transfer_bearer);
  rlc_cfg.am.tx.max_retx_thresh = static_cast<unsigned>(rlc_max_retx_threshold::t32);
  ASSERT_NO_FATAL_FAILURE(create_and_connect_bearers(
      transfer_bearer, make_ue_pdcp_config(transfer_bearer), make_gnb_pdcp_config(transfer_bearer), rlc_cfg));
  ASSERT_NO_FATAL_FAILURE(
      configure_security_both_sides(make_default_security_config(transfer_bearer), transfer_bearer));
  link.emplace(*ue.rlc, *gnb.rlc, loopback_link_config{.loss_seed = 451});
  link->set_loss_rate(link_direction::ul, 0.10);
  link->set_loss_rate(link_direction::dl, 0.10);

  const auto numbered_payload = [](unsigned index, link_direction direction) {
    return std::array<uint8_t, 4>{static_cast<uint8_t>(index), static_cast<uint8_t>(direction), 0x00, 0xff};
  };

  // Pace each direction at one SDU per tick to stay within the RLC SDU queue capacity.
  for (unsigned i = 0; i != nof_sdus; ++i) {
    ASSERT_NO_FATAL_FAILURE(send_sdu(link_direction::ul, numbered_payload(i, link_direction::ul)));
    ASSERT_NO_FATAL_FAILURE(send_sdu(link_direction::dl, numbered_payload(i, link_direction::dl)));
    advance_ms(1ms);
  }

  // STATUS feedback and retransmission recover data gaps as per TS 38.322, Sections 5.3.2 and 5.3.4.
  advance_ms(500ms);
  EXPECT_GT(link->dropped_pdus(link_direction::ul), 0U);
  EXPECT_GT(link->dropped_pdus(link_direction::dl), 0U);
  expect_no_control_events();
  ASSERT_EQ(received_ul_sdus().size(), nof_sdus);
  ASSERT_EQ(received_dl_sdus().size(), nof_sdus);
  for (unsigned i = 0; i != nof_sdus; ++i) {
    SCOPED_TRACE(i);
    EXPECT_EQ(received_ul_sdus()[i].sdu, numbered_payload(i, link_direction::ul));
    EXPECT_EQ(received_dl_sdus()[i].sdu, numbered_payload(i, link_direction::dl));
  }
}

class UeGnbLoopbackRlcAmDirectionTest : public UeGnbLoopbackRlcAmTest,
                                        public ::testing::WithParamInterface<link_direction>
{};

TEST_P(UeGnbLoopbackRlcAmDirectionTest, recovers_lost_status_on_next_poll_without_duplicate_delivery)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-07");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(am_bearer));
  const std::chrono::milliseconds poll_retransmit{make_rlc_config(am_bearer).am.tx.t_poll_retx};
  const auto                      data_direction   = GetParam();
  const bool                      is_uplink        = data_direction == link_direction::ul;
  const auto                      status_direction = is_uplink ? link_direction::dl : link_direction::ul;
  const auto&                     received         = is_uplink ? received_ul_sdus() : received_dl_sdus();
  auto*                           data_tx          = (is_uplink ? ue : gnb).rlc->get_tx_lower_layer_interface();

  // Only the receiving side can send on the reverse path, so its first PDU is a STATUS.
  link->drop_next(status_direction, 1);
  ASSERT_NO_FATAL_FAILURE(send_sdu(data_direction, payload));
  advance_ms(1ms);
  ASSERT_EQ(received.size(), 1U);
  EXPECT_EQ(received.front().sdu, payload);
  EXPECT_EQ(link->delivered_pdus(data_direction), 1U);
  // The UL pump runs before the DL pump, so a UE STATUS departs on the next tick.
  if (!is_uplink) {
    EXPECT_EQ(link->dropped_pdus(status_direction), 0U);
    advance_ms(1ms);
  }
  ASSERT_EQ(link->dropped_pdus(status_direction), 1U);
  EXPECT_EQ(link->delivered_pdus(status_direction), 0U);

  // A repeat poll prompts a fresh STATUS as per TS 38.322, Sections 5.3.3.4 and 5.3.4.
  advance_ms(poll_retransmit + 1ms);
  const auto delivered_data = link->delivered_pdus(data_direction);
  EXPECT_GE(delivered_data, 2U);
  EXPECT_GE(link->delivered_pdus(status_direction), 1U);
  EXPECT_EQ(data_tx->get_buffer_state().pending_bytes, 0U);

  // An acknowledged poll stops t-PollRetransmit as per TS 38.322, Section 5.3.3.3.
  advance_ms(poll_retransmit);
  EXPECT_EQ(link->delivered_pdus(data_direction), delivered_data);
  EXPECT_EQ(received.size(), 1U);
  expect_no_control_events();
}

TEST_P(UeGnbLoopbackRlcAmDirectionTest, reports_max_retransmissions_on_the_transmitting_side)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-07");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(am_bearer));
  const auto                      direction = GetParam();
  const bool                      is_uplink = direction == link_direction::ul;
  const auto&                     sender    = is_uplink ? ue.capture : gnb.capture;
  const auto&                     receiver  = is_uplink ? gnb.capture : ue.capture;
  const auto                      am_tx     = make_rlc_config(am_bearer).am.tx;
  const std::chrono::milliseconds poll_retransmit{am_tx.t_poll_retx};

  link->set_loss_rate(direction, 1.0);
  ASSERT_NO_FATAL_FAILURE(send_sdu(direction, payload));
  advance_ms(1ms + am_tx.max_retx_thresh * poll_retransmit);
  ASSERT_EQ(link->dropped_pdus(direction), 1U + am_tx.max_retx_thresh);
  EXPECT_TRUE(sender.control_events.empty());

  // RETX_COUNT starts at zero on the first retry as per TS 38.322, Section 5.3.2.
  advance_ms(2 * poll_retransmit);
  ASSERT_EQ(sender.control_events.size(), 1U);
  EXPECT_EQ(sender.control_events.front(), loopback_bearer_capture::control_event::rlc_max_retx);
  EXPECT_TRUE(receiver.control_events.empty());
  EXPECT_EQ(link->delivered_pdus(direction), 0U);
  EXPECT_TRUE(receiver.received_sdus.empty());
}

INSTANTIATE_TEST_SUITE_P(DataDirection,
                         UeGnbLoopbackRlcAmDirectionTest,
                         ::testing::Values(link_direction::ul, link_direction::dl),
                         [](const ::testing::TestParamInfo<link_direction>& param_info) {
                           return param_info.param == link_direction::ul ? "UL" : "DL";
                         });

} // namespace
