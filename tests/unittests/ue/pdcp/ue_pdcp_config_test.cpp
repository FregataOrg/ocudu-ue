// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include "ocudu/ue/pdcp/ue_pdcp_config.h"
#include <initializer_list>
#include <utility>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

class pdcp_test_notifiers final : public pdcp_tx_lower_notifier,
                                  public pdcp_tx_upper_control_notifier,
                                  public pdcp_rx_upper_data_notifier,
                                  public pdcp_rx_upper_control_notifier
{
public:
  void on_new_pdu(byte_buffer pdu, bool) override { tx_pdu = std::move(pdu); }
  void on_new_sdu(byte_buffer sdu, bool) override { rx_sdu = std::move(sdu); }
  void on_discard_pdu(uint32_t) override { ADD_FAILURE() << "Unexpected PDU discard"; }
  void on_protocol_failure() override { ADD_FAILURE() << "Unexpected protocol failure"; }
  void on_integrity_failure() override { ADD_FAILURE() << "Unexpected integrity failure"; }
  void on_max_count_reached() override { ADD_FAILURE() << "Unexpected COUNT notification"; }
  void on_resume_required() override { ADD_FAILURE() << "Unexpected resume request"; }

  byte_buffer tx_pdu;
  byte_buffer rx_sdu;
};

class ue_pdcp_config_test : public ue_deterministic_test
{
protected:
  void SetUp() override
  {
    add_worker(dl_worker);
    add_worker(crypto_worker);
  }

  ~ue_pdcp_config_test() override { stop_workers(); }

  void expect_ue_defaults(const pdcp_config& config)
  {
    EXPECT_EQ(config.tx.direction, pdcp_security_direction::uplink);
    EXPECT_EQ(config.rx.direction, pdcp_security_direction::downlink);
    EXPECT_FALSE(config.header_compression.has_value());
    EXPECT_FALSE(config.tx.status_report_required);
    EXPECT_FALSE(config.rx.out_of_order_delivery);
    EXPECT_EQ(config.custom.metrics_period, timer_duration::zero());
    EXPECT_EQ(config.custom.metrics_notifier, nullptr);
    EXPECT_EQ(config.custom.tx.max_count.notify, pdcp_tx_default_max_count_notify);
    EXPECT_EQ(config.custom.tx.max_count.hard, pdcp_tx_default_max_count_hard);
    EXPECT_EQ(config.custom.rx.max_count.notify, pdcp_rx_default_max_count_notify);
    EXPECT_EQ(config.custom.rx.max_count.hard, pdcp_rx_default_max_count_hard);
    EXPECT_LT(config.custom.tx.max_count.notify, config.custom.tx.max_count.hard);
    EXPECT_LT(config.custom.rx.max_count.notify, config.custom.rx.max_count.hard);
    EXPECT_LT(config.custom.rx.max_count.hard, config.custom.tx.max_count.hard);
    EXPECT_FALSE(config.custom.tx.warn_on_drop);
    EXPECT_FALSE(config.custom.tx.test_mode);
    EXPECT_FALSE(config.custom.rx.warn_on_drop);
  }

  void exercise_entity(rb_id_t rb_id, const pdcp_config& config)
  {
    pdcp_test_notifiers notifiers;
    auto                entity = create_ue_pdcp_entity({.rb_id              = rb_id,
                                                        .config             = config,
                                                        .tx_lower           = notifiers,
                                                        .tx_upper_cn        = notifiers,
                                                        .rx_upper_dn        = notifiers,
                                                        .rx_upper_cn        = notifiers,
                                                        .ctrl_timer_factory = ctrl_timer_factory,
                                                        .ctrl_executor      = ctrl_worker,
                                                        .ul_executor        = rt_worker,
                                                        .dl_executor        = dl_worker,
                                                        .crypto_executor    = crypto_worker});
    ASSERT_NE(entity, nullptr);
    auto& tx_lower   = entity->get_tx_lower_interface();
    auto& tx_control = entity->get_tx_upper_control_interface();
    auto& rx_control = entity->get_rx_upper_control_interface();
    EXPECT_EQ(tx_control.get_sn_size(), config.tx.sn_size);
    EXPECT_EQ(rx_control.get_sn_size(), config.rx.sn_size);

    if (config.rb_type == pdcp_rb_type::drb) {
      constexpr uint32_t rlc_buffer_size = 1024;
      tx_lower.handle_desired_buffer_size_notification(rlc_buffer_size);

      // DRBs need a security engine even when both protections are disabled.
      const security::sec_128_as_config security_config{.domain      = security::sec_domain::up,
                                                        .k_128_int   = std::nullopt,
                                                        .k_128_enc   = {},
                                                        .integ_algo  = std::nullopt,
                                                        .cipher_algo = security::ciphering_algorithm::nea0};
      tx_control.configure_security(
          security_config, security::integrity_enabled::off, security::ciphering_enabled::off);
      rx_control.configure_security(
          security_config, security::integrity_enabled::off, security::ciphering_enabled::off);
    }

    const std::initializer_list<uint8_t> payload = {0x12, 0x34, 0x56};
    auto                                 sdu     = byte_buffer::create(payload);
    ASSERT_TRUE(sdu.has_value());
    entity->get_tx_upper_data_interface().handle_sdu(std::move(*sdu));
    EXPECT_TRUE(crypto_worker.try_run_next());
    EXPECT_TRUE(rt_worker.try_run_next());
    run_pending();
    ASSERT_FALSE(notifiers.tx_pdu.empty());
    tx_lower.handle_transmit_notification(0);
    if (config.rlc_mode == pdcp_rlc_mode::am) {
      tx_lower.handle_delivery_notification(0);
    }

    auto pdu = byte_buffer_chain::create(std::move(notifiers.tx_pdu));
    ASSERT_TRUE(pdu.has_value());
    entity->get_rx_lower_interface().handle_pdu(std::move(*pdu));
    EXPECT_TRUE(crypto_worker.try_run_next());
    EXPECT_TRUE(dl_worker.try_run_next());
    run_pending();
    EXPECT_EQ(notifiers.rx_sdu, payload);

    entity->stop();
    entity.reset();
    advance_ms(1);
    EXPECT_EQ(timers.nof_running_timers(), 0U);
  }

  manual_task_worker dl_worker{16, false, true};
  manual_task_worker crypto_worker{16, false, true};
};

} // namespace

TEST(pdcp_count_config_test, default_rx_and_gnb_srb_count_limits)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-14");

  // OCUDU chooses the guard thresholds for the non-wrapping COUNT in TS 38.323, Section 6.3.5.
  const pdcp_custom_config_rx default_rx;
  EXPECT_EQ(default_rx.max_count.notify, pdcp_rx_default_max_count_notify);
  EXPECT_EQ(default_rx.max_count.hard, pdcp_rx_default_max_count_hard);

  const auto gnb_srb = pdcp_make_default_srb_config();
  const auto rx      = gnb_srb.get_rx_config().custom.max_count;
  const auto tx      = gnb_srb.get_tx_config().custom.max_count;
  EXPECT_EQ(rx.notify, pdcp_rx_default_max_count_notify);
  EXPECT_EQ(rx.hard, pdcp_rx_default_max_count_hard);
  EXPECT_EQ(tx.notify, pdcp_tx_default_max_count_notify);
  EXPECT_EQ(tx.hard, pdcp_tx_default_max_count_hard);
  EXPECT_LT(rx.notify, rx.hard);
  EXPECT_LT(tx.notify, tx.hard);
  EXPECT_LT(rx.hard, tx.hard);
}

TEST_F(ue_pdcp_config_test, srb_configuration)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03", "UE-P0-14");
  const auto config = make_ue_srb_pdcp_config();

  EXPECT_EQ(config.rb_type, pdcp_rb_type::srb);
  EXPECT_EQ(config.rlc_mode, pdcp_rlc_mode::am);
  EXPECT_EQ(config.tx.sn_size, pdcp_sn_size::size12bits);
  EXPECT_EQ(config.rx.sn_size, pdcp_sn_size::size12bits);
  EXPECT_EQ(pdcp_window_size(pdcp_sn_size_to_uint(config.rx.sn_size)), 2048U);
  EXPECT_EQ(config.tx.discard_timer, pdcp_discard_timer::infinity);
  EXPECT_EQ(config.rx.t_reordering, pdcp_t_reordering::infinity);
  EXPECT_TRUE(config.integrity_protection_required);
  EXPECT_TRUE(config.ciphering_required);
  ASSERT_NO_FATAL_FAILURE(expect_ue_defaults(config));
}

TEST_F(ue_pdcp_config_test, drb_with_12_bit_sn_and_rlc_am)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03", "UE-P0-14");
  const auto config = make_ue_drb_pdcp_config(
      pdcp_sn_size::size12bits, pdcp_rlc_mode::am, pdcp_discard_timer::ms100, pdcp_t_reordering::ms50, true, false);

  EXPECT_EQ(config.rb_type, pdcp_rb_type::drb);
  EXPECT_EQ(config.rlc_mode, pdcp_rlc_mode::am);
  EXPECT_EQ(config.tx.sn_size, pdcp_sn_size::size12bits);
  EXPECT_EQ(config.rx.sn_size, pdcp_sn_size::size12bits);
  EXPECT_EQ(config.tx.discard_timer, pdcp_discard_timer::ms100);
  EXPECT_EQ(config.rx.t_reordering, pdcp_t_reordering::ms50);
  EXPECT_TRUE(config.integrity_protection_required);
  EXPECT_FALSE(config.ciphering_required);
  ASSERT_NO_FATAL_FAILURE(expect_ue_defaults(config));
}

TEST_F(ue_pdcp_config_test, drb_with_18_bit_sn_and_rlc_um)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03", "UE-P0-14");
  const auto config = make_ue_drb_pdcp_config(
      pdcp_sn_size::size18bits, pdcp_rlc_mode::um, pdcp_discard_timer::ms150, pdcp_t_reordering::ms20, false, true);

  EXPECT_EQ(config.rb_type, pdcp_rb_type::drb);
  EXPECT_EQ(config.rlc_mode, pdcp_rlc_mode::um);
  EXPECT_EQ(config.tx.sn_size, pdcp_sn_size::size18bits);
  EXPECT_EQ(config.rx.sn_size, pdcp_sn_size::size18bits);
  EXPECT_EQ(config.tx.discard_timer, pdcp_discard_timer::ms150);
  EXPECT_EQ(config.rx.t_reordering, pdcp_t_reordering::ms20);
  EXPECT_FALSE(config.integrity_protection_required);
  EXPECT_TRUE(config.ciphering_required);
  ASSERT_NO_FATAL_FAILURE(expect_ue_defaults(config));
}

TEST_F(ue_pdcp_config_test, creates_srb_entity)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03");
  ASSERT_NO_FATAL_FAILURE(exercise_entity(srb_id_t::srb1, make_ue_srb_pdcp_config()));
}

TEST_F(ue_pdcp_config_test, creates_12_bit_drb_entity)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03");
  const auto config = make_ue_drb_pdcp_config(
      pdcp_sn_size::size12bits, pdcp_rlc_mode::am, pdcp_discard_timer::ms100, pdcp_t_reordering::ms50, false, false);
  ASSERT_NO_FATAL_FAILURE(exercise_entity(drb_id_t::drb1, config));
}

TEST_F(ue_pdcp_config_test, creates_18_bit_drb_entity)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-03");
  const auto config = make_ue_drb_pdcp_config(
      pdcp_sn_size::size18bits, pdcp_rlc_mode::um, pdcp_discard_timer::ms150, pdcp_t_reordering::ms20, false, false);
  ASSERT_NO_FATAL_FAILURE(exercise_entity(drb_id_t::drb1, config));
}
