// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include <array>
#include <chrono>
#include <utility>
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;
using namespace std::chrono_literals;

namespace {

using sdu_payload = std::array<uint8_t, 4>;

constexpr std::array timer_payloads = {sdu_payload{0x00, 0x12, 0xff, 0x34},
                                       sdu_payload{0x56, 0xff, 0x78, 0x00},
                                       sdu_payload{0x90, 0xab, 0x00, 0xcd},
                                       sdu_payload{0xff, 0xde, 0xf0, 0x00}};

constexpr span<const sdu_payload> test_sdus = timer_payloads;

const loopback_bearer_config reordering_bearer = {.rb_id         = drb_id_t::drb1,
                                                  .mode          = pdcp_rlc_mode::um,
                                                  .drb_integrity = false,
                                                  .ciphering     = false,
                                                  .discard_timer = pdcp_discard_timer::infinity,
                                                  .t_reordering  = pdcp_t_reordering::ms50};

class pdcp_timers_test : public ue_gnb_loopback_fixture, public ::testing::WithParamInterface<link_direction>
{
protected:
  const link_direction direction = GetParam();

  const loopback_bearer& sender() const { return direction == link_direction::ul ? ue : gnb; }

  const auto& received_sdus() const
  {
    return direction == link_direction::ul ? received_ul_sdus() : received_dl_sdus();
  }

  void send_sdus(span<const sdu_payload> sdus)
  {
    for (const auto& payload : sdus) {
      auto sdu = byte_buffer::create(payload);
      ASSERT_TRUE(sdu.has_value());
      if (direction == link_direction::ul) {
        send_ul_sdu(std::move(sdu.value()));
      } else {
        send_dl_sdu(std::move(sdu.value()));
      }
    }
  }

  void expect_received_sdus(span<const sdu_payload> expected_sdus) const
  {
    const auto& actual_sdus = received_sdus();
    ASSERT_EQ(actual_sdus.size(), expected_sdus.size());
    for (size_t i = 0; i != expected_sdus.size(); ++i) {
      SCOPED_TRACE(i);
      EXPECT_EQ(actual_sdus[i].sdu, expected_sdus[i]);
    }
  }

  void TearDown() override
  {
    ue_gnb_loopback_fixture::TearDown();
    EXPECT_TRUE(ue.capture.control_events.empty());
    EXPECT_TRUE(gnb.capture.control_events.empty());
  }
};

TEST_P(pdcp_timers_test, discard_timer_removes_queued_sdus_from_rlc)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-09");
  auto bearer          = reordering_bearer;
  bearer.discard_timer = pdcp_discard_timer::ms50;
  bearer.t_reordering  = pdcp_t_reordering::ms20;
  const std::chrono::milliseconds discard_timeout{static_cast<unsigned>(bearer.discard_timer)};
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer));

  EXPECT_FALSE(link->is_paused(direction));
  link->pause(direction);
  EXPECT_TRUE(link->is_paused(direction));
  EXPECT_FALSE(link->is_paused(direction == link_direction::ul ? link_direction::dl : link_direction::ul));

  ASSERT_NO_FATAL_FAILURE(send_sdus(test_sdus.first(3)));
  run_pending();
  auto&       rlc_tx             = *sender().rlc->get_tx_lower_layer_interface();
  const auto& discarded_pdcp_sns = sender().interconnect.discarded_pdcp_sns();
  ASSERT_GT(rlc_tx.get_buffer_state().pending_bytes, 0U);
  EXPECT_TRUE(received_sdus().empty());

  advance_ms(discard_timeout - 1ms);
  EXPECT_GT(rlc_tx.get_buffer_state().pending_bytes, 0U);
  EXPECT_TRUE(discarded_pdcp_sns.empty());
  EXPECT_EQ(link->delivered_pdus(direction), 0U);

  // Expiry signals discard to the lower layer for PDUs already queued there, as per TS 38.323, Sections 5.3 and 7.3.
  advance_ms(6ms);
  EXPECT_EQ(discarded_pdcp_sns, (std::vector<uint32_t>{0, 1, 2}));
  EXPECT_EQ(rlc_tx.get_buffer_state().pending_bytes, 0U);

  link->resume(direction);
  EXPECT_FALSE(link->is_paused(direction));
  advance_ms(1ms);
  EXPECT_EQ(link->delivered_pdus(direction), 0U);
  EXPECT_TRUE(received_sdus().empty());

  const auto fresh_sdu = test_sdus.last(1);
  ASSERT_NO_FATAL_FAILURE(send_sdus(fresh_sdu));
  // The fresh SDU follows the discarded sequence numbers, so the receiver can wait for t-Reordering.
  advance_ms(1ms + std::chrono::milliseconds{static_cast<unsigned>(bearer.t_reordering)});
  EXPECT_EQ(link->delivered_pdus(direction), 1U);
  EXPECT_EQ(link->dropped_pdus(direction), 0U);
  expect_received_sdus(fresh_sdu);
}

TEST_P(pdcp_timers_test, reordering_timer_releases_later_sdus_in_order_after_loss)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-09");
  const std::chrono::milliseconds reordering_timeout{static_cast<unsigned>(reordering_bearer.t_reordering)};
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(reordering_bearer));
  link->drop_next(direction, 1);
  ASSERT_NO_FATAL_FAILURE(send_sdus(test_sdus));

  // Receiving PDCP starts t-Reordering at the gap, as per TS 38.323, Sections 5.2.2.1 and 7.3.
  advance_ms(1ms);
  ASSERT_EQ(link->dropped_pdus(direction), 1U);
  ASSERT_EQ(link->delivered_pdus(direction), 3U);
  EXPECT_TRUE(received_sdus().empty());

  advance_ms(reordering_timeout - 1ms);
  EXPECT_TRUE(received_sdus().empty());

  // Expiry releases the stored SDUs in COUNT order, as per TS 38.323, Section 5.2.2.2.
  advance_ms(1ms);
  expect_received_sdus(test_sdus.last(3));
}

TEST_P(pdcp_timers_test, delivers_in_order_sdus_without_waiting_for_reordering_timer)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-09");
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(reordering_bearer));
  const auto in_order_sdus = test_sdus.first(3);
  ASSERT_NO_FATAL_FAILURE(send_sdus(in_order_sdus));

  // Receiving PDCP delivers contiguous SDUs on arrival, as per TS 38.323, Section 5.2.2.1.
  advance_ms(1ms);
  EXPECT_EQ(link->dropped_pdus(direction), 0U);
  EXPECT_EQ(link->delivered_pdus(direction), in_order_sdus.size());
  expect_received_sdus(in_order_sdus);
}

INSTANTIATE_TEST_SUITE_P(directions,
                         pdcp_timers_test,
                         ::testing::Values(link_direction::ul, link_direction::dl),
                         [](const ::testing::TestParamInfo<link_direction>& param_info) {
                           return param_info.param == link_direction::ul ? "ul" : "dl";
                         });

} // namespace
