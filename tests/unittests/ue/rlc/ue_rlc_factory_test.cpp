// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "tests/ocudu_test_requirements.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include "ocudu/rlc/rlc_factory.h"
#include "ocudu/rlc/rlc_resource_defaults.h"
#include "ocudu/rlc/rlc_window_seg_pool_factory.h"
#include "ocudu/support/test_utils.h"
#include "ocudu/ue/rlc/ue_rlc_factory.h"
#include <array>
#include <optional>
#include <string>
#include <vector>

using namespace ocudu;
using namespace ocudu::oue;

namespace {

// Bind the RLC sink before the test main initializes the logger.
log_sink_message_spy& rlc_logs = []() -> log_sink_message_spy& {
  auto  sink = std::make_unique<log_sink_message_spy>(ocudulog::get_default_log_formatter());
  auto* spy  = sink.get();
  if (not ocudulog::install_custom_sink(log_sink_message_spy::name(), std::move(sink))) {
    report_fatal_error("Unable to install RLC log sink");
  }
  ocudulog::fetch_basic_logger("RLC", *spy);
  return *spy;
}();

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
    stop_entity(entity);
    ue_deterministic_test::TearDown();
  }

  void stop_entity(std::unique_ptr<rlc_entity>& bearer)
  {
    if (bearer != nullptr) {
      EXPECT_TRUE(ctrl_worker.defer([&bearer]() { bearer->stop(); }));
      run_pending();
      bearer.reset();
    }
  }

  void create_ue_entity(rb_id_t               rb_id,
                        const rlc_config&     config,
                        rlc_pcap*             pcap    = nullptr,
                        rlc_metrics_notifier* metrics = nullptr)
  {
    entity = create_ue_rlc_entity({
        .rb_id             = rb_id,
        .config            = config,
        .rx_upper_dn       = &notifiers,
        .tx_upper_dn       = &notifiers,
        .tx_upper_cn       = &notifiers,
        .tx_lower_dn       = &notifiers,
        .timers            = &timers,
        .rt_executor       = &rt_worker,
        .ctrl_executor     = &ctrl_worker,
        .rlc_metrics_notif = metrics,
        .pcap_writer       = pcap,
    });
  }

  void check_entity_interfaces(rb_id_t rb_id, const rlc_config& config)
  {
    create_ue_entity(rb_id, config);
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
  const rlc_config um_config{.mode = rlc_mode::um_bidir,
                             .um   = {.rx = {.sn_field_length = rlc_um_sn_size::size6bits, .t_reassembly = 10},
                                      .tx = {.sn_field_length  = rlc_um_sn_size::size6bits,
                                             .pdcp_sn_len      = pdcp_sn_size::size12bits,
                                             .queue_size       = 16,
                                             .queue_size_bytes = 4096}}};
  const rlc_config tm_config{.mode = rlc_mode::tm, .tm = {.tx = {.queue_size = 16, .queue_size_bytes = 4096}}};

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
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(drb_id_t::drb1, um_config));
}

TEST_F(ue_rlc_factory_test, creates_tm_entity_without_metrics_notifier)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-02");
  rlc_config config     = tm_config;
  config.metrics_period = std::chrono::milliseconds{1};
  ASSERT_NO_FATAL_FAILURE(check_entity_interfaces(srb_id_t::srb0, config));
  advance_ms(1);
}

class rlc_pcap_spy : public null_rlc_pcap
{
public:
  bool is_write_enabled() const override { return true; }
  void push_pdu(const pcap_rlc_pdu_context& context, const span<uint8_t>) override
  {
    tx_directions.push_back(context.direction);
  }
  void push_pdu(const pcap_rlc_pdu_context& context, const byte_buffer_slice&) override
  {
    rx_directions.push_back(context.direction);
  }

  std::vector<uint8_t> tx_directions;
  std::vector<uint8_t> rx_directions;
};

class rlc_metrics_spy : public rlc_metrics_notifier
{
public:
  void report_metrics(const rlc_metrics& metrics) override { report = metrics; }

  std::optional<rlc_metrics> report;
};

class ue_rlc_diagnostics_test : public ue_rlc_factory_test, public testing::WithParamInterface<rlc_mode>
{
protected:
  void SetUp() override
  {
    rlc_logs.reset();
    logger.info.set_enabled(true);
  }

  void TearDown() override
  {
    stop_entity(gnb_entity);
    ue_rlc_factory_test::TearDown();
    logger.info.set_enabled(info_was_enabled);
  }

  void create_gnb_entity(rb_id_t rb_id, const rlc_config& config)
  {
    rlc_entity_creation_message msg{
        .gnb_du_id         = int_to_gnb_du_id(7),
        .ue_index          = to_du_ue_index(11),
        .rb_id             = rb_id,
        .config            = config,
        .rx_upper_dn       = &notifiers,
        .tx_upper_dn       = &notifiers,
        .tx_upper_cn       = &notifiers,
        .tx_lower_dn       = &notifiers,
        .timers            = &timers,
        .pcell_executor    = &rt_worker,
        .ue_executor       = &ctrl_worker,
        .rlc_metrics_notif = &gnb_metrics,
        .pcap_writer       = &gnb_pcap,
        .pdu_recycler      = &gnb_recycler,
    };
    if (config.mode == rlc_mode::um_bidir) {
      gnb_rx_pool        = make_rlc_drb_rx_window_seg_pool(1, rlc_drb_rx_window_seg_size);
      msg.drb_um_rx_pool = &gnb_rx_pool->get_pool_of_type<rlc_rx_um_sdu_info>();
    } else if (config.mode == rlc_mode::am) {
      gnb_rx_pool        = make_rlc_drb_rx_window_seg_pool(8, rlc_drb_rx_window_seg_size);
      gnb_tx_pool        = make_rlc_drb_tx_window_seg_pool(8, rlc_drb_tx_window_seg_size);
      msg.drb_am_rx_pool = &gnb_rx_pool->get_pool_of_type<rlc_rx_am_sdu_info>();
      msg.drb_am_tx_pool = &gnb_tx_pool->get_pool_of_type<rlc_tx_am_sdu_info>();
    }
    gnb_entity = create_rlc_entity(msg);
  }

  void make_data_pdu(rlc_entity& tx, byte_buffer_slice& pdu)
  {
    auto sdu = byte_buffer::create({0x80, 0x01, 0x42});
    ASSERT_TRUE(sdu.has_value());
    tx.get_tx_upper_layer_data_interface()->handle_sdu(std::move(sdu.value()), false);

    std::array<uint8_t, 16> grant{};
    const size_t            pdu_size = tx.get_tx_lower_layer_interface()->pull_pdu(grant);
    ASSERT_GT(pdu_size, 0);
    auto buffer = byte_buffer_slice::create(span<const uint8_t>(grant).first(pdu_size));
    ASSERT_TRUE(buffer.has_value());
    pdu = std::move(buffer.value());
  }

  rlc_pcap_spy    gnb_pcap;
  rlc_pcap_spy    ue_pcap;
  rlc_metrics_spy gnb_metrics;
  rlc_metrics_spy ue_metrics;

private:
  ocudulog::basic_logger&                                       logger           = ocudulog::fetch_basic_logger("RLC");
  const bool                                                    info_was_enabled = logger.info.enabled();
  byte_buffer_recycler                                          gnb_recycler{ctrl_worker, 16, logger};
  std::unique_ptr<rlc_drb_rx_window_seg_pool, rlc_pool_deleter> gnb_rx_pool;
  std::unique_ptr<rlc_drb_tx_window_seg_pool, rlc_pool_deleter> gnb_tx_pool;

protected:
  std::unique_ptr<rlc_entity> gnb_entity;
};

TEST_P(ue_rlc_diagnostics_test, labels_directions_from_the_local_endpoint_role)
{
  OCUDU_TEST_REQUIREMENTS("UE-P0-16");

  const bool tm         = GetParam() == rlc_mode::tm;
  rlc_config config     = tm ? tm_config : (GetParam() == rlc_mode::am ? am_config : um_config);
  config.metrics_period = std::chrono::milliseconds{1};
  const rb_id_t rb_id   = tm ? rb_id_t{srb_id_t::srb0} : rb_id_t{drb_id_t::drb1};
  create_gnb_entity(rb_id, config);
  create_ue_entity(rb_id, config, &ue_pcap, &ue_metrics);
  ASSERT_NE(gnb_entity, nullptr);
  ASSERT_NE(entity, nullptr);

  // Exchange data PDUs as per TS 38.322, Sections 4.2.1 and 5.2.
  // Pull both before delivery so the AM transmitter has no pending STATUS PDU.
  byte_buffer_slice dl_pdu;
  byte_buffer_slice ul_pdu;
  ASSERT_NO_FATAL_FAILURE(make_data_pdu(*gnb_entity, dl_pdu));
  ASSERT_NO_FATAL_FAILURE(make_data_pdu(*entity, ul_pdu));
  entity->get_rx_lower_layer_interface()->handle_pdu(std::move(dl_pdu));
  gnb_entity->get_rx_lower_layer_interface()->handle_pdu(std::move(ul_pdu));
  run_pending();

  const std::string bearer = tm ? "SRB0" : "DRB1";
  EXPECT_TRUE(rlc_logs.has_message("du=7 ue=11 " + bearer + " DL: TX PDU."));
  EXPECT_TRUE(rlc_logs.has_message("du=7 ue=11 " + bearer + " UL: RX SDU."));
  EXPECT_TRUE(rlc_logs.has_message("ue " + bearer + " UL: TX PDU."));
  EXPECT_TRUE(rlc_logs.has_message("ue " + bearer + " DL: RX SDU."));
  EXPECT_FALSE(rlc_logs.has_message("du=0"));

  // The PCAP direction byte is 0 for uplink and 1 for downlink.
  EXPECT_EQ(gnb_pcap.tx_directions, std::vector<uint8_t>{1});
  EXPECT_EQ(gnb_pcap.rx_directions, std::vector<uint8_t>{0});
  EXPECT_EQ(ue_pcap.tx_directions, std::vector<uint8_t>{0});
  EXPECT_EQ(ue_pcap.rx_directions, std::vector<uint8_t>{1});

  advance_ms(1);
  ASSERT_TRUE(gnb_metrics.report.has_value());
  ASSERT_TRUE(ue_metrics.report.has_value());
  EXPECT_EQ(gnb_metrics.report->role, rlc_entity_role::gnb);
  EXPECT_EQ(gnb_metrics.report->du_index, int_to_gnb_du_id(7));
  EXPECT_EQ(gnb_metrics.report->ue_index, to_du_ue_index(11));
  EXPECT_EQ(ue_metrics.report->role, rlc_entity_role::ue);
  EXPECT_EQ(ue_metrics.report->du_index, gnb_du_id_t::invalid);
  EXPECT_EQ(ue_metrics.report->ue_index, du_ue_index_t::INVALID_DU_UE_INDEX);
  const rlc_metrics ue_snapshot = entity->get_metrics();
  EXPECT_EQ(ue_snapshot.role, rlc_entity_role::ue);
  EXPECT_EQ(ue_snapshot.du_index, gnb_du_id_t::invalid);
  EXPECT_EQ(ue_snapshot.ue_index, du_ue_index_t::INVALID_DU_UE_INDEX);
}

INSTANTIATE_TEST_SUITE_P(rlc_modes,
                         ue_rlc_diagnostics_test,
                         testing::Values(rlc_mode::tm, rlc_mode::um_bidir, rlc_mode::am));

} // namespace
