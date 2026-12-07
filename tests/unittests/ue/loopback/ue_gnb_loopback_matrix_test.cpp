// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ue_gnb_loopback_fixture.h"
#include "fmt/format.h"
#include <array>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ocudu::oue {
namespace {

using namespace std::chrono_literals;
using security::ciphering_algorithm;
using security::integrity_algorithm;

constexpr unsigned nof_sdus = 20;

struct matrix_param {
  rb_id_t             rb_id;
  pdcp_rlc_mode       mode;
  pdcp_sn_size        sn_size;
  ciphering_algorithm cipher;
  integrity_algorithm integrity;
};

bool is_valid(const matrix_param& param)
{
  // TS 38.323, Section 6.2.2.1, and TS 38.331, Section 9.2.1, specify SRB1 with 12-bit PDCP SN and RLC AM.
  if (param.rb_id.is_srb() && (param.mode != pdcp_rlc_mode::am || param.sn_size != pdcp_sn_size::size12bits)) {
    return false;
  }

  // TS 33.501, Annex D.1, limits NIA0 to unauthenticated emergency signalling. TS 38.331, Section 5.3.1.2,
  // pairs it with NEA0. DRBs without integrity leave the algorithm unset.
  return param.integrity != integrity_algorithm::nia0 ||
         (param.rb_id.is_srb() && param.cipher == ciphering_algorithm::nea0);
}

std::vector<matrix_param> valid_matrix_params()
{
  constexpr std::array ciphers = {
      ciphering_algorithm::nea0, ciphering_algorithm::nea1, ciphering_algorithm::nea2, ciphering_algorithm::nea3};
  constexpr std::array integrity_algorithms = {
      integrity_algorithm::nia0, integrity_algorithm::nia1, integrity_algorithm::nia2, integrity_algorithm::nia3};

  std::vector<matrix_param> params;
  for (rb_id_t rb_id : {rb_id_t{srb_id_t::srb1}, rb_id_t{drb_id_t::drb1}}) {
    for (auto mode : {pdcp_rlc_mode::am, pdcp_rlc_mode::um}) {
      for (auto sn_size : {pdcp_sn_size::size12bits, pdcp_sn_size::size18bits}) {
        for (auto cipher : ciphers) {
          for (auto integrity : integrity_algorithms) {
            matrix_param param{rb_id, mode, sn_size, cipher, integrity};
            if (is_valid(param)) {
              params.push_back(param);
            }
          }
        }
      }
    }
  }
  return params;
}

std::string matrix_param_name(const ::testing::TestParamInfo<matrix_param>& param_info)
{
  const auto& param = param_info.param;
  return fmt::format("{}_{}_SN{}_NEA{}_NIA{}",
                     param.rb_id,
                     param.mode == pdcp_rlc_mode::am ? "AM" : "UM",
                     pdcp_sn_size_to_uint(param.sn_size),
                     param.cipher,
                     param.integrity);
}

std::array<uint8_t, 4> numbered_payload(unsigned index, link_direction direction)
{
  return {static_cast<uint8_t>(index), static_cast<uint8_t>(direction), 0x00, 0xff};
}

class ue_gnb_loopback_matrix_test : public ue_gnb_loopback_fixture, public ::testing::WithParamInterface<matrix_param>
{
protected:
  void expect_delivery(link_direction direction, bool is_am)
  {
    const auto& received = direction == link_direction::ul ? received_ul_sdus() : received_dl_sdus();
    const auto  dropped  = link->dropped_pdus(direction);
    SCOPED_TRACE(direction == link_direction::ul ? "UL" : "DL");
    EXPECT_GT(dropped, 0U);
    if (is_am) {
      EXPECT_EQ(received.size(), nof_sdus);
    } else {
      // Each small SDU fits in one UM PDU. Only link drops can account for missing SDUs.
      EXPECT_EQ(received.size() + dropped, nof_sdus);
      EXPECT_GE(received.size(), nof_sdus / 2);
    }

    unsigned next_index = 0;
    for (const auto& [sdu, integrity_verified] : received) {
      ASSERT_FALSE(sdu.empty());
      const unsigned index = sdu[0];
      SCOPED_TRACE(index);
      EXPECT_LT(index, nof_sdus);
      EXPECT_GE(index, next_index);
      EXPECT_EQ(sdu, numbered_payload(index, direction));
      // The generic integrity engine reports success when it verifies the zero MAC-I for NIA0.
      EXPECT_TRUE(integrity_verified);
      next_index = index + 1;
    }
  }
};

TEST_P(ue_gnb_loopback_matrix_test, transfers_numbered_sdus_over_seeded_loss)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-11");
  const auto& param = GetParam();
  const bool  is_am = param.mode == pdcp_rlc_mode::am;

  // TS 38.323, Sections 5.8 and 5.9, apply the configured security to PDCP data in each direction.
  const loopback_bearer_config bearer{.rb_id         = param.rb_id,
                                      .mode          = param.mode,
                                      .drb_sn_size   = param.sn_size,
                                      .drb_integrity = true,
                                      .ciphering     = true,
                                      .int_algo      = param.integrity,
                                      .ciph_algo     = param.cipher,
                                      .discard_timer = pdcp_discard_timer::infinity,
                                      .t_reordering  = is_am ? pdcp_t_reordering::ms1000 : pdcp_t_reordering::ms20};
  auto                         rlc_cfg = make_rlc_config(bearer);
  if (is_am) {
    rlc_cfg.am.tx.max_retx_thresh = static_cast<unsigned>(rlc_max_retx_threshold::t32);
  }
  ASSERT_NO_FATAL_FAILURE(
      create_and_connect_bearers(bearer, make_ue_pdcp_config(bearer), make_gnb_pdcp_config(bearer), rlc_cfg));
  ASSERT_NO_FATAL_FAILURE(configure_security_both_sides(make_default_security_config(bearer), bearer));
  link.emplace(*ue.rlc, *gnb.rlc, loopback_link_config{.loss_seed = 3});
  link->set_loss_rate(link_direction::ul, 0.05);
  link->set_loss_rate(link_direction::dl, 0.05);

  // Pace each direction at one SDU per tick to leave room for retransmissions.
  for (unsigned index = 0; index != nof_sdus; ++index) {
    auto ul_sdu = byte_buffer::create(numbered_payload(index, link_direction::ul));
    auto dl_sdu = byte_buffer::create(numbered_payload(index, link_direction::dl));
    ASSERT_TRUE(ul_sdu.has_value());
    ASSERT_TRUE(dl_sdu.has_value());
    send_ul_sdu(std::move(ul_sdu.value()));
    send_dl_sdu(std::move(dl_sdu.value()));
    advance_ms(1ms);
  }

  if (is_am) {
    for (auto remaining = 250ms;
         remaining > 0ms && (received_ul_sdus().size() < nof_sdus || received_dl_sdus().size() < nof_sdus);
         remaining -= 1ms) {
      advance_ms(1ms);
    }
  } else {
    // TS 38.323, Section 5.2.2.2, restarts t-Reordering if SDUs still await delivery after expiry.
    const std::chrono::milliseconds reordering_timeout{static_cast<unsigned>(bearer.t_reordering)};
    advance_ms(2 * reordering_timeout);
  }

  EXPECT_TRUE(ue.capture.control_events.empty());
  EXPECT_TRUE(gnb.capture.control_events.empty());
  expect_delivery(link_direction::ul, is_am);
  expect_delivery(link_direction::dl, is_am);
}

INSTANTIATE_TEST_SUITE_P(AlgorithmMatrix,
                         ue_gnb_loopback_matrix_test,
                         ::testing::ValuesIn(valid_matrix_params()),
                         matrix_param_name);

} // namespace
} // namespace ocudu::oue
