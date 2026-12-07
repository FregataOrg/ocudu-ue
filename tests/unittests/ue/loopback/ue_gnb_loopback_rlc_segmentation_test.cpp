// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include <array>
#include <chrono>
#include <numeric>
#include <string>
#include <tuple>
#include <utility>

using namespace ocudu;
using namespace ocudu::oue;
using namespace std::chrono_literals;

namespace {

using sdu_payload = std::array<uint8_t, 1500>;

constexpr size_t single_pdu_grant   = 1520;
constexpr size_t segment_loss_grant = 500;

struct rlc_test_mode {
  const char*    name;
  pdcp_rlc_mode  mode;
  rlc_am_sn_size am_sn_size = rlc_am_sn_size::size12bits;
  rlc_um_sn_size um_sn_size = rlc_um_sn_size::size6bits;
};

constexpr rlc_test_mode am12{.name = "am12", .mode = pdcp_rlc_mode::am, .am_sn_size = rlc_am_sn_size::size12bits};
constexpr rlc_test_mode am18{.name = "am18", .mode = pdcp_rlc_mode::am, .am_sn_size = rlc_am_sn_size::size18bits};
constexpr rlc_test_mode um6{.name = "um6", .mode = pdcp_rlc_mode::um, .um_sn_size = rlc_um_sn_size::size6bits};
constexpr rlc_test_mode um12{.name = "um12", .mode = pdcp_rlc_mode::um, .um_sn_size = rlc_um_sn_size::size12bits};

const char* direction_name(link_direction dir)
{
  return dir == link_direction::ul ? "ul" : "dl";
}

sdu_payload make_payload(uint8_t first_byte)
{
  sdu_payload payload{};
  std::iota(payload.begin(), payload.end(), first_byte);
  return payload;
}

class rlc_segmentation_fixture : public ue_gnb_loopback_fixture
{
protected:
  static loopback_bearer_config make_bearer(const rlc_test_mode& mode)
  {
    return {.rb_id         = drb_id_t::drb1,
            .mode          = mode.mode,
            .drb_integrity = false,
            .ciphering     = false,
            .discard_timer = pdcp_discard_timer::infinity,
            .am_sn_size    = mode.am_sn_size,
            .um_sn_size    = mode.um_sn_size};
  }

  void send_sdu(link_direction dir, span<const uint8_t> payload)
  {
    auto sdu = byte_buffer::create(payload);
    ASSERT_TRUE(sdu.has_value());
    if (dir == link_direction::ul) {
      send_ul_sdu(std::move(sdu.value()));
    } else {
      send_dl_sdu(std::move(sdu.value()));
    }
  }

  const auto& received_sdus(link_direction dir) const
  {
    return dir == link_direction::ul ? received_ul_sdus() : received_dl_sdus();
  }

  rlc_entity& receiver_rlc(link_direction dir) { return dir == link_direction::ul ? *gnb.rlc : *ue.rlc; }

  void set_up_bearers_with_metrics(const loopback_bearer_config& bearer,
                                   const loopback_link_config&   link_cfg,
                                   std::chrono::milliseconds     metrics_period)
  {
    rlc_config rlc_cfg     = make_rlc_config(bearer);
    rlc_cfg.metrics_period = metrics_period;
    ASSERT_NO_FATAL_FAILURE(
        create_and_connect_bearers(bearer, make_ue_pdcp_config(bearer), make_gnb_pdcp_config(bearer), rlc_cfg));
    configure_security_both_sides(make_default_security_config(bearer), bearer);
    link.emplace(*ue.rlc, *gnb.rlc, link_cfg);
  }

  void TearDown() override
  {
    ue_gnb_loopback_fixture::TearDown();
    EXPECT_TRUE(ue.capture.control_events.empty());
    EXPECT_TRUE(gnb.capture.control_events.empty());
  }
};

using grant_params = std::tuple<rlc_test_mode, size_t>;

class rlc_grant_sweep_test : public rlc_segmentation_fixture, public ::testing::WithParamInterface<grant_params>
{};

TEST_P(rlc_grant_sweep_test, reassembles_sdus_in_both_directions)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-08");
  const auto& [mode, grant] = GetParam();
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(make_bearer(mode), {.grant_size_bytes = grant}));

  // TS 38.322 §§4.2.1.2.2 and 4.2.1.3.2 require segmentation when the grant cannot fit the full PDU.
  // The largest full PDU adds two PDCP header bytes (TS 38.323 §6.2.2.2) and three RLC header bytes
  // (TS 38.322 §6.2.2.4).
  for (link_direction dir : {link_direction::ul, link_direction::dl}) {
    SCOPED_TRACE(direction_name(dir));
    const auto payload = make_payload(dir == link_direction::ul ? 0x12 : 0x56);
    link->reset_counters();
    ASSERT_NO_FATAL_FAILURE(send_sdu(dir, payload));

    // The default byte budget lets the link drain every segment in one tick. A second tick drains the AM feedback
    // in the reverse direction before the next measurement.
    advance_ms(2);
    ASSERT_EQ(received_sdus(dir).size(), 1U);
    EXPECT_EQ(received_sdus(dir).front().sdu, span<const uint8_t>(payload));
    EXPECT_EQ(link->dropped_pdus(dir), 0U);
    if (grant == single_pdu_grant) {
      EXPECT_EQ(link->delivered_pdus(dir), 1U);
    } else {
      EXPECT_GT(link->delivered_pdus(dir), 1U);
    }
  }
}

INSTANTIATE_TEST_SUITE_P(rlc_modes,
                         rlc_grant_sweep_test,
                         ::testing::Combine(::testing::Values(am12, am18, um6, um12),
                                            ::testing::Values(size_t{20}, size_t{50}, size_t{100}, single_pdu_grant)),
                         [](const ::testing::TestParamInfo<grant_params>& param_info) {
                           const auto& mode = std::get<0>(param_info.param);
                           return std::string(mode.name) + "_grant" + std::to_string(std::get<1>(param_info.param));
                         });

using loss_params = std::tuple<rlc_test_mode, link_direction>;

std::string loss_case_name(const ::testing::TestParamInfo<loss_params>& param_info)
{
  const auto& [mode, dir] = param_info.param;
  return std::string(mode.name) + "_" + direction_name(dir);
}

class rlc_um_segment_loss_test : public rlc_segmentation_fixture, public ::testing::WithParamInterface<loss_params>
{};

TEST_P(rlc_um_segment_loss_test, discards_incomplete_sdu_and_delivers_later_sdu)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-08");
  const auto& [mode, dir]                = GetParam();
  const auto                      bearer = make_bearer(mode);
  const std::chrono::milliseconds reassembly{make_rlc_config(bearer).um.rx.t_reassembly};
  const std::chrono::milliseconds reordering{static_cast<unsigned>(bearer.t_reordering)};
  ASSERT_NO_FATAL_FAILURE(set_up_bearers_with_metrics(bearer, {.grant_size_bytes = segment_loss_grant}, 1000ms));

  const auto lost_payload  = make_payload(dir == link_direction::ul ? 0x12 : 0x34);
  const auto later_payload = make_payload(dir == link_direction::ul ? 0x56 : 0x78);

  link->drop_next(dir, 1);
  ASSERT_NO_FATAL_FAILURE(send_sdu(dir, lost_payload));
  advance_ms(1);
  EXPECT_TRUE(received_sdus(dir).empty());
  EXPECT_EQ(link->dropped_pdus(dir), 1U);
  EXPECT_EQ(link->dropped_bytes(dir), segment_loss_grant);
  EXPECT_EQ(link->delivered_pdus(dir), 3U);
  EXPECT_EQ(receiver_rlc(dir).get_metrics().rx.num_lost_pdus, 0U);

  ASSERT_NO_FATAL_FAILURE(send_sdu(dir, later_payload));
  advance_ms(1);
  EXPECT_TRUE(received_sdus(dir).empty());
  EXPECT_EQ(receiver_rlc(dir).get_metrics().rx.num_lost_pdus, 0U);

  // Arrival of the complete second SDU advances RX_Next_Highest past RX_Next_Reassembly,
  // starting RLC UM t-Reassembly (TS 38.322 §5.2.2.2.3) and PDCP t-Reordering (TS 38.323 §5.2.2.1).
  // Verify RLC UM discards the incomplete SDU on the exact t-Reassembly expiry tick (TS 38.322 §5.2.2.2.4)
  // while PDCP still holds the second SDU until t-Reordering expires (TS 38.323 §5.2.2.2).
  advance_ms(reassembly - 1ms);
  EXPECT_EQ(receiver_rlc(dir).get_metrics().rx.num_lost_pdus, 0U);
  EXPECT_TRUE(received_sdus(dir).empty());

  advance_ms(1ms);
  EXPECT_EQ(receiver_rlc(dir).get_metrics().rx.num_lost_pdus, 1U);
  EXPECT_TRUE(received_sdus(dir).empty());

  ASSERT_GT(reordering, reassembly);
  advance_ms(reordering - reassembly - 1ms);
  EXPECT_TRUE(received_sdus(dir).empty());

  advance_ms(1ms);
  ASSERT_EQ(received_sdus(dir).size(), 1U);
  EXPECT_EQ(received_sdus(dir).front().sdu, span<const uint8_t>(later_payload));
  EXPECT_EQ(receiver_rlc(dir).get_metrics().rx.num_lost_pdus, 1U);
  EXPECT_EQ(link->dropped_pdus(dir), 1U);
  EXPECT_EQ(link->delivered_pdus(dir), 7U);
}

INSTANTIATE_TEST_SUITE_P(um_modes,
                         rlc_um_segment_loss_test,
                         ::testing::Combine(::testing::Values(um6, um12),
                                            ::testing::Values(link_direction::ul, link_direction::dl)),
                         loss_case_name);

class rlc_am_segment_loss_test : public rlc_segmentation_fixture, public ::testing::WithParamInterface<loss_params>
{};

TEST_P(rlc_am_segment_loss_test, retransmits_only_the_missing_segment)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-08");
  const auto& [mode, dir]                     = GetParam();
  const auto                      bearer      = make_bearer(mode);
  const auto                      reverse_dir = dir == link_direction::ul ? link_direction::dl : link_direction::ul;
  const std::chrono::milliseconds poll_retransmit{make_rlc_config(bearer).am.tx.t_poll_retx};
  ASSERT_NO_FATAL_FAILURE(set_up_bearers(bearer, {.grant_size_bytes = segment_loss_grant}));

  const auto payload = make_payload(dir == link_direction::ul ? 0x12 : 0x34);
  link->drop_next(dir, 1);
  ASSERT_NO_FATAL_FAILURE(send_sdu(dir, payload));
  advance_ms(1);
  EXPECT_TRUE(received_sdus(dir).empty());
  EXPECT_EQ(link->dropped_pdus(dir), 1U);
  EXPECT_EQ(link->dropped_bytes(dir), segment_loss_grant);
  ASSERT_EQ(link->delivered_pdus(dir), 3U);
  const size_t bytes_before_retx  = link->delivered_bytes(dir);
  const size_t status_before_retx = link->delivered_pdus(reverse_dir);

  // Recovery occurs via a STATUS NACK triggered by t-Reassembly expiry (TS 38.322 §§5.2.3.2.4, 5.3.2, and 5.3.4)
  // before t-PollRetransmit expires.
  advance_ms(poll_retransmit - 1ms);
  ASSERT_EQ(received_sdus(dir).size(), 1U);
  EXPECT_EQ(received_sdus(dir).front().sdu, span<const uint8_t>(payload));
  EXPECT_GT(link->delivered_pdus(reverse_dir), status_before_retx);
  EXPECT_EQ(link->dropped_pdus(dir), 1U);

  // Only the sender carries data, so every additional byte in this direction belongs to the retransmission.
  const size_t retransmitted_bytes = link->delivered_bytes(dir) - bytes_before_retx;
  EXPECT_LT(retransmitted_bytes, payload.size());
  EXPECT_EQ(retransmitted_bytes, link->dropped_bytes(dir));
  EXPECT_EQ(link->delivered_pdus(dir), 4U);
}

INSTANTIATE_TEST_SUITE_P(am_modes,
                         rlc_am_segment_loss_test,
                         ::testing::Combine(::testing::Values(am12, am18),
                                            ::testing::Values(link_direction::ul, link_direction::dl)),
                         loss_case_name);

} // namespace
