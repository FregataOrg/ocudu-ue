// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include "ocudu/ue/rlc/ue_rlc_factory.h"

using namespace ocudu;
using namespace ocudu::oue;

namespace {

class rlc_test_notifiers final : public rlc_rx_upper_layer_data_notifier,
                                 public rlc_tx_upper_layer_data_notifier,
                                 public rlc_tx_upper_layer_control_notifier,
                                 public rlc_tx_lower_layer_notifier
{
public:
  void on_new_sdu(byte_buffer_chain) override {}
  void on_transmitted_sdu(uint32_t, uint32_t) override {}
  void on_delivered_sdu(uint32_t) override {}
  void on_retransmitted_sdu(uint32_t) override {}
  void on_delivered_retransmitted_sdu(uint32_t) override {}
  void on_protocol_failure(rb_id_t) override {}
  void on_max_retx(rb_id_t) override {}
  void on_buffer_state_update(const rlc_buffer_state&) override {}
};

class ue_rlc_factory_test : public ue_deterministic_test
{
protected:
  void TearDown() override
  {
    if (entity != nullptr) {
      EXPECT_TRUE(ctrl_worker.defer([this]() { entity->stop(); }));
      run_pending();
      entity.reset();
    }
    ue_deterministic_test::TearDown();
  }

  void check_entity_interfaces(rb_id_t rb_id, const rlc_config& config)
  {
    entity = create_ue_rlc_entity({
        .rb_id         = rb_id,
        .config        = config,
        .rx_upper_dn   = &notifiers,
        .tx_upper_dn   = &notifiers,
        .tx_upper_cn   = &notifiers,
        .tx_lower_dn   = &notifiers,
        .timers        = &timers,
        .rt_executor   = &rt_worker,
        .ctrl_executor = &ctrl_worker,
    });

    ASSERT_NE(entity, nullptr);
    EXPECT_NE(entity->get_tx_upper_layer_data_interface(), nullptr);
    EXPECT_NE(entity->get_tx_lower_layer_interface(), nullptr);
    EXPECT_NE(entity->get_rx_lower_layer_interface(), nullptr);
  }

  const rlc_config am_config{
      .mode = rlc_mode::am,
      .am   = {.rx = {.sn_field_length = rlc_am_sn_size::size12bits, .t_reassembly = 10, .t_status_prohibit = 5},
               .tx = {.sn_field_length  = rlc_am_sn_size::size12bits,
                      .pdcp_sn_len      = pdcp_sn_size::size12bits,
                      .t_poll_retx      = 20,
                      .max_retx_thresh  = 4,
                      .poll_pdu         = 8,
                      .poll_byte        = -1,
                      .queue_size       = 16,
                      .queue_size_bytes = 4096}}};

private:
  rlc_test_notifiers          notifiers;
  std::unique_ptr<rlc_entity> entity;
};

TEST_F(ue_rlc_factory_test, creates_am_data_bearer)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-02");
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(drb_id_t::drb1, am_config));
}

TEST_F(ue_rlc_factory_test, creates_am_signalling_bearer)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-02");
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(srb_id_t::srb1, am_config));
}

TEST_F(ue_rlc_factory_test, creates_um_entity)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-02");
  const rlc_config config{.mode = rlc_mode::um_bidir,
                          .um   = {.rx = {.sn_field_length = rlc_um_sn_size::size6bits, .t_reassembly = 10},
                                   .tx = {.sn_field_length  = rlc_um_sn_size::size6bits,
                                          .pdcp_sn_len      = pdcp_sn_size::size12bits,
                                          .queue_size       = 16,
                                          .queue_size_bytes = 4096}}};
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(drb_id_t::drb1, config));
}

TEST_F(ue_rlc_factory_test, creates_tm_entity_without_metrics_notifier)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-02");
  const rlc_config config{.mode           = rlc_mode::tm,
                          .tm             = {.tx = {.queue_size = 16, .queue_size_bytes = 4096}},
                          .metrics_period = std::chrono::milliseconds{1}};
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(srb_id_t::srb0, config));
  advance_ms(1);
}

} // namespace
