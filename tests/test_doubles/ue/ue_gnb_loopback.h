// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "tests/test_doubles/security/security_test_keys.h"
#include "ocudu/pdcp/pdcp_factory.h"
#include "ocudu/pdcp/pdcp_metrics.h"
#include "ocudu/rlc/rlc_factory.h"
#include "ocudu/rlc/rlc_resource_defaults.h"
#include "ocudu/rlc/rlc_srb_config_factory.h"
#include "ocudu/rlc/rlc_window_seg_pool_factory.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/math/math_utils.h"
#include "ocudu/ue/pdcp/ue_pdcp_config.h"
#include "ocudu/ue/rlc/ue_rlc_factory.h"
#include <algorithm>
#include <array>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace ocudu::oue {

/// Uplink from UE to gNB and downlink from gNB to UE.
enum class link_direction { ul, dl };

struct loopback_link_config {
  size_t   grant_size_bytes      = 1500;
  size_t   per_tick_budget_bytes = std::numeric_limits<size_t>::max();
  uint32_t loss_seed             = 0;
};

/// Simulated MAC grants and PDU delivery between two RLC entities.
class loopback_link
{
public:
  loopback_link(rlc_entity& ue_rlc, rlc_entity& gnb_rlc, const loopback_link_config& config) :
    paths{link_path{*ue_rlc.get_tx_lower_layer_interface(), *gnb_rlc.get_rx_lower_layer_interface()},
          link_path{*gnb_rlc.get_tx_lower_layer_interface(), *ue_rlc.get_rx_lower_layer_interface()}},
    scratch(config.grant_size_bytes),
    per_tick_budget_bytes(config.per_tick_budget_bytes),
    loss_rng(config.loss_seed)
  {
  }

  /// Transfers pending RLC PDUs for one direction within its grant budget for this tick.
  void pump(link_direction dir) { pump_with_grant(dir, scratch.size()); }

  /// Transfers pending RLC PDUs using a grant up to the configured scratch size.
  void pump_with_grant(link_direction dir, size_t grant_size_bytes)
  {
    ocudu_assert(grant_size_bytes <= scratch.size(), "Loopback grant exceeds scratch buffer");
    auto& path = paths[index(dir)];
    if (path.paused) {
      return;
    }

    size_t remaining = per_tick_budget_bytes;
    while (remaining > 0 && path.tx.get_buffer_state().pending_bytes > 0) {
      const size_t grant   = std::min(grant_size_bytes, remaining);
      const size_t pdu_len = path.tx.pull_pdu(span<uint8_t>(scratch.data(), grant));
      if (pdu_len == 0) {
        break;
      }
      remaining -= pdu_len;

      if (should_drop(path)) {
        ++path.counters.dropped_pdus;
        path.counters.dropped_bytes += pdu_len;
        continue;
      }

      span<uint8_t> pdu_bytes(scratch.data(), pdu_len);
      if (path.pdu_mutator) {
        path.pdu_mutator(pdu_bytes);
      }

      auto pdu = byte_buffer::create(pdu_bytes);
      report_fatal_error_if_not(pdu.has_value(), "Failed to allocate a loopback RLC PDU");
      ++path.counters.delivered_pdus;
      path.counters.delivered_bytes += pdu_len;
      path.rx.handle_pdu(byte_buffer_slice(std::move(pdu.value())));
    }
  }

  /// Pauses PDU transfer in the given direction.
  void pause(link_direction dir) { paths[index(dir)].paused = true; }

  /// Resumes PDU transfer in the given direction.
  void resume(link_direction dir) { paths[index(dir)].paused = false; }

  /// Returns whether PDU transfer in the given direction is paused.
  bool is_paused(link_direction dir) const { return paths[index(dir)].paused; }

  /// Sets how many of the next pulled PDUs to drop in the given direction.
  void drop_next(link_direction dir, uint32_t count) { paths[index(dir)].pending_drops = count; }

  /// Sets or clears the callback for PDUs delivered in the given direction.
  /// The mutable PDU span is valid only during the callback.
  void set_pdu_mutator(link_direction dir, std::function<void(span<uint8_t>)> mutator)
  {
    paths[index(dir)].pdu_mutator = std::move(mutator);
  }

  /// Sets the drop probability for PDUs after the requested deterministic drops.
  void set_loss_rate(link_direction dir, double rate)
  {
    ocudu_assert(rate >= 0.0 && rate <= 1.0, "Invalid loopback loss rate: {}", rate);
    paths[index(dir)].loss_rate = rate;
  }

  size_t delivered_pdus(link_direction dir) const { return paths[index(dir)].counters.delivered_pdus; }
  size_t dropped_pdus(link_direction dir) const { return paths[index(dir)].counters.dropped_pdus; }
  size_t delivered_bytes(link_direction dir) const { return paths[index(dir)].counters.delivered_bytes; }
  size_t dropped_bytes(link_direction dir) const { return paths[index(dir)].counters.dropped_bytes; }

  /// Clears PDU and byte counts for both directions.
  void reset_counters()
  {
    for (auto& path : paths) {
      path.counters = {};
    }
  }

private:
  struct pdu_counters {
    size_t delivered_pdus  = 0;
    size_t dropped_pdus    = 0;
    size_t delivered_bytes = 0;
    size_t dropped_bytes   = 0;
  };

  struct link_path {
    rlc_tx_lower_layer_interface& tx;
    rlc_rx_lower_layer_interface& rx;
    uint32_t                      pending_drops = 0;
    double                        loss_rate     = 0.0;
    pdu_counters                  counters      = {};
    bool                          paused        = false;

    std::function<void(span<uint8_t>)> pdu_mutator = {};
  };

  static size_t index(link_direction dir) { return static_cast<size_t>(dir); }

  bool should_drop(link_path& path)
  {
    if (path.pending_drops > 0) {
      --path.pending_drops;
      return true;
    }
    return path.loss_rate > 0.0 && std::bernoulli_distribution(path.loss_rate)(loss_rng);
  }

  std::array<link_path, 2> paths;
  std::vector<uint8_t>     scratch;
  size_t                   per_tick_budget_bytes;
  std::mt19937             loss_rng;
};

/// Local PDCP/RLC interconnect for one bearer.
class loopback_bearer_interconnect final : public pdcp_tx_lower_notifier,
                                           public rlc_rx_upper_layer_data_notifier,
                                           public rlc_tx_upper_layer_data_notifier
{
public:
  void connect(pdcp_entity& pdcp, rlc_tx_upper_layer_data_interface& rlc_tx_interface)
  {
    rlc_tx  = &rlc_tx_interface;
    pdcp_tx = &pdcp.get_tx_lower_interface();
    pdcp_rx = &pdcp.get_rx_lower_interface();
    last_ack_sn.reset();
  }

  void disconnect()
  {
    rlc_tx  = nullptr;
    pdcp_tx = nullptr;
    pdcp_rx = nullptr;
  }

  /// Returns the PDCP sequence numbers whose discard requests reached RLC TX.
  const std::vector<uint32_t>& discarded_pdcp_sns() const { return discard_requests; }

  /// Returns the latest RLC AM acknowledgement for a new PDCP PDU.
  std::optional<uint32_t> last_delivered_pdcp_sn() const { return last_ack_sn; }

private:
  void on_new_pdu(byte_buffer pdu, bool is_retx) override
  {
    if (rlc_tx != nullptr) {
      rlc_tx->handle_sdu(std::move(pdu), is_retx);
    }
  }

  void on_discard_pdu(uint32_t pdcp_sn) override
  {
    if (rlc_tx != nullptr) {
      discard_requests.push_back(pdcp_sn);
      rlc_tx->discard_sdu(pdcp_sn, 1);
    }
  }

  void on_new_sdu(byte_buffer_chain sdu) override
  {
    if (pdcp_rx != nullptr) {
      pdcp_rx->handle_pdu(std::move(sdu));
    }
  }

  void on_transmitted_sdu(uint32_t pdcp_sn, uint32_t desired_buffer_size) override
  {
    if (pdcp_tx != nullptr) {
      pdcp_tx->handle_desired_buffer_size_notification(desired_buffer_size);
      pdcp_tx->handle_transmit_notification(pdcp_sn);
    }
  }

  void on_delivered_sdu(uint32_t pdcp_sn) override
  {
    if (pdcp_tx != nullptr) {
      pdcp_tx->handle_delivery_notification(pdcp_sn);
      last_ack_sn = pdcp_sn;
    }
  }

  void on_retransmitted_sdu(uint32_t pdcp_sn) override
  {
    if (pdcp_tx != nullptr) {
      pdcp_tx->handle_retransmit_notification(pdcp_sn);
    }
  }

  void on_delivered_retransmitted_sdu(uint32_t pdcp_sn) override
  {
    if (pdcp_tx != nullptr) {
      pdcp_tx->handle_delivery_retransmitted_notification(pdcp_sn);
    }
  }

  rlc_tx_upper_layer_data_interface* rlc_tx  = nullptr;
  pdcp_tx_lower_interface*           pdcp_tx = nullptr;
  pdcp_rx_lower_interface*           pdcp_rx = nullptr;
  std::vector<uint32_t>              discard_requests;
  std::optional<uint32_t>            last_ack_sn;
};

class loopback_bearer_capture final : public pdcp_rx_upper_data_notifier,
                                      public pdcp_rx_upper_control_notifier,
                                      public pdcp_tx_upper_control_notifier,
                                      public rlc_tx_upper_layer_control_notifier,
                                      public rlc_tx_lower_layer_notifier,
                                      public pdcp_metrics_notifier,
                                      public rlc_metrics_notifier
{
public:
  struct received_sdu {
    byte_buffer sdu;
    bool        integrity_verified;
  };

  enum class control_event {
    pdcp_protocol_failure,
    pdcp_integrity_failure,
    pdcp_max_count_reached,
    pdcp_resume_required,
    rlc_protocol_failure,
    rlc_max_retx
  };

  /// Streams received SDUs to a verifier when a handler is set.
  void set_rx_handler(std::function<void(const byte_buffer&, bool)> handler) { rx_handler = std::move(handler); }

  std::vector<received_sdu>  received_sdus;
  std::vector<control_event> control_events;
  rlc_buffer_state           last_buffer_state;

private:
  void on_new_sdu(byte_buffer sdu, bool integrity_verified) override
  {
    if (rx_handler) {
      rx_handler(sdu, integrity_verified);
    } else {
      received_sdus.push_back({std::move(sdu), integrity_verified});
    }
  }

  void on_protocol_failure() override { control_events.push_back(control_event::pdcp_protocol_failure); }
  void on_integrity_failure() override { control_events.push_back(control_event::pdcp_integrity_failure); }
  void on_max_count_reached() override { control_events.push_back(control_event::pdcp_max_count_reached); }
  void on_resume_required() override { control_events.push_back(control_event::pdcp_resume_required); }
  void on_protocol_failure(rb_id_t) override { control_events.push_back(control_event::rlc_protocol_failure); }
  void on_max_retx(rb_id_t) override { control_events.push_back(control_event::rlc_max_retx); }
  void on_buffer_state_update(const rlc_buffer_state& state) override { last_buffer_state = state; }
  void report_metrics(const pdcp_metrics_container&) override {}
  void report_metrics(const rlc_metrics&) override {}

  std::function<void(const byte_buffer&, bool)> rx_handler;
};

/// Bearer settings with unprotected DRB transfer when integrity and ciphering are disabled.
struct loopback_bearer_config {
  rb_id_t                       rb_id;
  pdcp_rlc_mode                 mode;
  pdcp_sn_size                  drb_sn_size   = pdcp_sn_size::size12bits;
  bool                          drb_integrity = true;
  bool                          ciphering     = true;
  security::integrity_algorithm int_algo      = security::integrity_algorithm::nia2;
  security::ciphering_algorithm ciph_algo     = security::ciphering_algorithm::nea2;
  pdcp_discard_timer            discard_timer = pdcp_discard_timer::ms100;
  pdcp_t_reordering             t_reordering  = pdcp_t_reordering::ms20;
  rlc_am_sn_size                am_sn_size    = rlc_am_sn_size::size12bits;
  rlc_um_sn_size                um_sn_size    = rlc_um_sn_size::size6bits;
};

struct loopback_bearer {
  loopback_bearer_interconnect interconnect;
  loopback_bearer_capture      capture;
  std::unique_ptr<rlc_entity>  rlc;
  std::unique_ptr<pdcp_entity> pdcp;

  void stop()
  {
    interconnect.disconnect();
    if (rlc != nullptr) {
      rlc->stop();
    }
    if (pdcp != nullptr) {
      pdcp->stop();
    }
  }
};

/// Matching UE and gNB bearers with a simulated link.
class ue_gnb_loopback
{
public:
  ue_gnb_loopback(timer_manager& timers_, manual_task_worker& rt_worker_, manual_task_worker& ctrl_worker_) :
    loopback_timers(timers_),
    loopback_rt_worker(rt_worker_),
    loopback_ctrl_worker(ctrl_worker_),
    loopback_ctrl_timer_factory(loopback_timers, loopback_ctrl_worker)
  {
  }

  /// Submits an uplink SDU to UE PDCP.
  void send_ul_sdu(byte_buffer sdu) { ue.pdcp->get_tx_upper_data_interface().handle_sdu(std::move(sdu)); }

  /// Submits a downlink SDU to gNB PDCP.
  void send_dl_sdu(byte_buffer sdu) { gnb.pdcp->get_tx_upper_data_interface().handle_sdu(std::move(sdu)); }

  /// Returns the SDUs received at the gNB.
  const auto& received_ul_sdus() const { return gnb.capture.received_sdus; }

  /// Returns the SDUs received at the UE.
  const auto& received_dl_sdus() const { return ue.capture.received_sdus; }

  pdcp_config make_ue_pdcp_config(const loopback_bearer_config& bearer)
  {
    pdcp_config ue_pdcp_cfg;
    if (bearer.rb_id.is_srb()) {
      ue_pdcp_cfg                    = make_ue_srb_pdcp_config();
      ue_pdcp_cfg.ciphering_required = bearer.ciphering;
    } else {
      ue_pdcp_cfg = make_ue_drb_pdcp_config(bearer.drb_sn_size,
                                            bearer.mode,
                                            bearer.discard_timer,
                                            bearer.t_reordering,
                                            bearer.drb_integrity,
                                            bearer.ciphering);
    }
    ue_pdcp_cfg.custom.metrics_notifier = &ue.capture;
    return ue_pdcp_cfg;
  }

  pdcp_config make_gnb_pdcp_config(const loopback_bearer_config& bearer)
  {
    pdcp_config gnb_pdcp_cfg{};
    if (bearer.rb_id.is_srb()) {
      gnb_pdcp_cfg = pdcp_make_default_srb_config();
    } else {
      gnb_pdcp_cfg.rb_type                       = pdcp_rb_type::drb;
      gnb_pdcp_cfg.rlc_mode                      = bearer.mode;
      gnb_pdcp_cfg.integrity_protection_required = bearer.drb_integrity;
      gnb_pdcp_cfg.tx                            = {.sn_size                = bearer.drb_sn_size,
                                                    .direction              = pdcp_security_direction::downlink,
                                                    .discard_timer          = bearer.discard_timer,
                                                    .status_report_required = false};
      gnb_pdcp_cfg.rx                            = {.sn_size               = bearer.drb_sn_size,
                                                    .direction             = pdcp_security_direction::uplink,
                                                    .out_of_order_delivery = false,
                                                    .t_reordering          = bearer.t_reordering};
    }
    gnb_pdcp_cfg.ciphering_required      = bearer.ciphering;
    gnb_pdcp_cfg.custom.metrics_notifier = &gnb.capture;
    return gnb_pdcp_cfg;
  }

  static rlc_config make_rlc_config(const loopback_bearer_config& bearer)
  {
    if (bearer.rb_id.is_srb()) {
      return make_default_srb_rlc_config();
    }

    rlc_config config{};
    if (bearer.mode == pdcp_rlc_mode::am) {
      config.mode = rlc_mode::am;
      config.am   = {.rx = {.sn_field_length = bearer.am_sn_size, .t_reassembly = 10, .t_status_prohibit = 5},
                     .tx = {.sn_field_length  = bearer.am_sn_size,
                            .pdcp_sn_len      = bearer.drb_sn_size,
                            .t_poll_retx      = 20,
                            .max_retx_thresh  = 4,
                            .poll_pdu         = 8,
                            .poll_byte        = -1,
                            .queue_size       = 32,
                            .queue_size_bytes = 64'000}};
    } else {
      config.mode = rlc_mode::um_bidir;
      config.um   = {.rx = {.sn_field_length = bearer.um_sn_size, .t_reassembly = 10},
                     .tx = {.sn_field_length  = bearer.um_sn_size,
                            .pdcp_sn_len      = bearer.drb_sn_size,
                            .queue_size       = 32,
                            .queue_size_bytes = 64'000}};
    }
    return config;
  }

  bool create_and_connect_bearers(const loopback_bearer_config& bearer,
                                  const pdcp_config&            ue_pdcp_cfg,
                                  const pdcp_config&            gnb_pdcp_cfg,
                                  const rlc_config&             rlc_cfg)
  {
    if (ue.rlc || gnb.rlc || ue.pdcp || gnb.pdcp ||
        !(bearer.rb_id.is_srb() ? bearer.mode == pdcp_rlc_mode::am : bearer.rb_id.is_drb())) {
      return false;
    }

    const rlc_mode expected_mode = bearer.mode == pdcp_rlc_mode::am ? rlc_mode::am : rlc_mode::um_bidir;
    if (rlc_cfg.mode != expected_mode || ue_pdcp_cfg.rlc_mode != bearer.mode || gnb_pdcp_cfg.rlc_mode != bearer.mode) {
      return false;
    }

    const bool     is_am          = rlc_cfg.mode == rlc_mode::am;
    const unsigned queue_capacity = is_am ? rlc_cfg.am.tx.queue_size : rlc_cfg.um.tx.queue_size;
    const unsigned queue_bytes    = is_am ? rlc_cfg.am.tx.queue_size_bytes : rlc_cfg.um.tx.queue_size_bytes;
    const unsigned am_tx_window   = is_am ? window_size(to_number(rlc_cfg.am.tx.sn_field_length)) : 0;
    const unsigned recycler_size  = std::max(queue_capacity, am_tx_window);
    auto&          rlc_logger     = ocudulog::fetch_basic_logger("RLC");
    ue_recycler.emplace(low_prio_worker, recycler_size, rlc_logger);
    gnb_recycler.emplace(low_prio_worker, recycler_size, rlc_logger);

    ue.rlc  = create_ue_rlc_entity({.rb_id             = bearer.rb_id,
                                    .config            = rlc_cfg,
                                    .rx_upper_dn       = &ue.interconnect,
                                    .tx_upper_dn       = &ue.interconnect,
                                    .tx_upper_cn       = &ue.capture,
                                    .tx_lower_dn       = &ue.capture,
                                    .timers            = &loopback_timers,
                                    .rt_executor       = &loopback_rt_worker,
                                    .ctrl_executor     = &loopback_ctrl_worker,
                                    .rlc_metrics_notif = &ue.capture,
                                    .pcap_writer       = &pcap,
                                    .pdu_recycler      = &*ue_recycler});
    gnb.rlc = create_gnb_rlc(bearer.rb_id, rlc_cfg);

    ue.pdcp = create_ue_pdcp_entity({.rb_id              = bearer.rb_id,
                                     .config             = ue_pdcp_cfg,
                                     .tx_lower           = ue.interconnect,
                                     .tx_upper_cn        = ue.capture,
                                     .rx_upper_dn        = ue.capture,
                                     .rx_upper_cn        = ue.capture,
                                     .ctrl_timer_factory = loopback_ctrl_timer_factory,
                                     .ctrl_executor      = loopback_ctrl_worker,
                                     .ul_executor        = loopback_ctrl_worker,
                                     .dl_executor        = loopback_ctrl_worker,
                                     .crypto_executor    = crypto_worker});
    pdcp_entity_creation_message gnb_pdcp_msg{.ue_index               = gnb_ue_index,
                                              .rb_id                  = bearer.rb_id,
                                              .config                 = gnb_pdcp_cfg,
                                              .tx_lower               = &gnb.interconnect,
                                              .tx_upper_cn            = &gnb.capture,
                                              .rx_upper_dn            = &gnb.capture,
                                              .rx_upper_cn            = &gnb.capture,
                                              .ue_ctrl_timer_factory  = loopback_ctrl_timer_factory,
                                              .ue_dl_executor         = &loopback_ctrl_worker,
                                              .ue_ul_executor         = &loopback_ctrl_worker,
                                              .ue_ctrl_executor       = &loopback_ctrl_worker,
                                              .crypto_executor        = &crypto_worker,
                                              .max_nof_crypto_workers = 1};
    gnb.pdcp = create_pdcp_entity(gnb_pdcp_msg);

    for (auto* endpoint : {&ue, &gnb}) {
      if (!endpoint->rlc || !endpoint->pdcp) {
        return false;
      }
      auto* rlc_tx = endpoint->rlc->get_tx_upper_layer_data_interface();
      if (!rlc_tx) {
        return false;
      }
      endpoint->interconnect.connect(*endpoint->pdcp, *rlc_tx);
      // Seed the buffer allowance so PDCP can admit its first DRB SDU.
      endpoint->pdcp->get_tx_lower_interface().handle_desired_buffer_size_notification(queue_bytes);
    }
    return true;
  }

  static security::sec_128_as_config make_default_security_config(const loopback_bearer_config& bearer)
  {
    return {.domain      = bearer.rb_id.is_srb() ? security::sec_domain::rrc : security::sec_domain::up,
            .k_128_int   = test_helpers::make_sec_128_key("00112233445566778899aabbccddeeff"),
            .k_128_enc   = test_helpers::make_sec_128_key("ffeeddccbbaa99887766554433221100"),
            .integ_algo  = bearer.int_algo,
            .cipher_algo = bearer.ciph_algo};
  }

  bool configure_security_both_sides(const security::sec_128_as_config& sec_cfg, const loopback_bearer_config& bearer)
  {
    if (!ue.pdcp || !gnb.pdcp) {
      return false;
    }
    const bool integrity_required = bearer.rb_id.is_srb() || bearer.drb_integrity;
    const auto integrity = integrity_required ? security::integrity_enabled::on : security::integrity_enabled::off;
    const auto ciphering = bearer.ciphering ? security::ciphering_enabled::on : security::ciphering_enabled::off;
    for (auto* endpoint : {&ue, &gnb}) {
      endpoint->pdcp->get_tx_upper_control_interface().configure_security(sec_cfg, integrity, ciphering);
      endpoint->pdcp->get_rx_upper_control_interface().configure_security(sec_cfg, integrity, ciphering);
    }
    return true;
  }

  /// Schedules the endpoint stop procedures on their control worker.
  bool stop_bearers()
  {
    return loopback_ctrl_worker.defer([this]() {
      ue.stop();
      gnb.stop();
    });
  }

  /// Flushes RLC buffers awaiting deferred destruction.
  void flush_recyclers()
  {
    if (ue_recycler) {
      ue_recycler->flush();
    }
    if (gnb_recycler) {
      gnb_recycler->flush();
    }
  }

  bool workers_idle() const
  {
    return !loopback_rt_worker.has_pending_tasks() && !loopback_ctrl_worker.has_pending_tasks() &&
           !crypto_worker.has_pending_tasks() && !low_prio_worker.has_pending_tasks();
  }

  manual_task_worker crypto_worker{1024, false, true};
  manual_task_worker low_prio_worker{1024, false, true};

private:
  static constexpr unsigned gnb_ue_index = 1;

  timer_manager&      loopback_timers;
  manual_task_worker& loopback_rt_worker;
  manual_task_worker& loopback_ctrl_worker;
  timer_factory       loopback_ctrl_timer_factory;

  std::unique_ptr<rlc_entity> create_gnb_rlc(rb_id_t rb_id, const rlc_config& config)
  {
    // gNB SRB RLC TX/delivery goes to PDCP TX in place of F1-C routing, harmless with an infinite discard timer.
    rlc_entity_creation_message msg{.gnb_du_id         = gnb_du_id_t::min,
                                    .ue_index          = to_du_ue_index(gnb_ue_index),
                                    .rb_id             = rb_id,
                                    .config            = config,
                                    .rx_upper_dn       = &gnb.interconnect,
                                    .tx_upper_dn       = &gnb.interconnect,
                                    .tx_upper_cn       = &gnb.capture,
                                    .tx_lower_dn       = &gnb.capture,
                                    .timers            = &loopback_timers,
                                    .pcell_executor    = &loopback_rt_worker,
                                    .ue_executor       = &loopback_ctrl_worker,
                                    .rlc_metrics_notif = &gnb.capture,
                                    .pcap_writer       = &pcap,
                                    .pdu_recycler      = &*gnb_recycler};

    if (config.mode == rlc_mode::um_bidir) {
      const unsigned rx_window = window_size(to_number(config.um.rx.sn_field_length));
      gnb_rx_pool              = make_rlc_drb_rx_window_seg_pool(divide_ceil(rx_window, rlc_drb_rx_window_seg_size),
                                                    rlc_drb_rx_window_seg_size);
      msg.drb_um_rx_pool       = &gnb_rx_pool->get_pool_of_type<rlc_rx_um_sdu_info>();
    } else {
      const unsigned rx_window = window_size(to_number(config.am.rx.sn_field_length));
      const unsigned tx_window = window_size(to_number(config.am.tx.sn_field_length));
      if (rb_id.is_srb()) {
        gnb_rx_pool        = make_rlc_srb_rx_window_seg_pool(divide_ceil(rx_window, rlc_srb_rx_window_seg_size),
                                                      rlc_srb_rx_window_seg_size);
        gnb_tx_pool        = make_rlc_srb_tx_window_seg_pool(divide_ceil(tx_window, rlc_srb_tx_window_seg_size),
                                                      rlc_srb_tx_window_seg_size);
        msg.srb_am_rx_pool = &gnb_rx_pool->get_pool_of_type<rlc_rx_am_sdu_info>();
        msg.srb_am_tx_pool = &gnb_tx_pool->get_pool_of_type<rlc_tx_am_sdu_info>();
      } else {
        gnb_rx_pool        = make_rlc_drb_rx_window_seg_pool(divide_ceil(rx_window, rlc_drb_rx_window_seg_size),
                                                      rlc_drb_rx_window_seg_size);
        gnb_tx_pool        = make_rlc_drb_tx_window_seg_pool(divide_ceil(tx_window, rlc_drb_tx_window_seg_size),
                                                      rlc_drb_tx_window_seg_size);
        msg.drb_am_rx_pool = &gnb_rx_pool->get_pool_of_type<rlc_rx_am_sdu_info>();
        msg.drb_am_tx_pool = &gnb_tx_pool->get_pool_of_type<rlc_tx_am_sdu_info>();
      }
    }
    return create_rlc_entity(msg);
  }

  null_rlc_pcap                                                 pcap;
  std::optional<byte_buffer_recycler>                           ue_recycler;
  std::optional<byte_buffer_recycler>                           gnb_recycler;
  std::unique_ptr<rlc_drb_rx_window_seg_pool, rlc_pool_deleter> gnb_rx_pool;
  std::unique_ptr<rlc_drb_tx_window_seg_pool, rlc_pool_deleter> gnb_tx_pool;

public:
  loopback_bearer              ue;
  loopback_bearer              gnb;
  std::optional<loopback_link> link;
};

} // namespace ocudu::oue
