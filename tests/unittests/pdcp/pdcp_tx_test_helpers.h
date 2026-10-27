// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "lib/pdcp/pdcp_entity_tx.h"
#include "pdcp_rohc_test_helpers.h"
#include "pdcp_test_vectors.h"
#include "ocudu/pdcp/pdcp_config.h"
#include "ocudu/pdcp/pdcp_entity.h"
#include "ocudu/support/bit_encoding.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/executors/task_worker_pool.h"
#include "ocudu/support/test_utils.h"
#include <gtest/gtest.h>
#include <queue>

namespace ocudu {

struct rohc_test_params {
  const char*                name;
  std::optional<rohc_config> config;
};

rohc_test_params cfg_rohc_disabled{.name = "rohc_disabled", .config = std::nullopt};
rohc_test_params cfg_rohc_uncompressed{.name = "rohc_uncompressed", .config = rohc_config{}};
rohc_test_params cfg_rohc_compressed{.name = "rohc_v1_RTP_UDP_IP_v1_UDP_IP_v1_IP",
                                     .config =
                                         rohc_config{.profiles = rohc_profile_config()
                                                                     .set_profile(rohc_profile::profile0x0001, true)
                                                                     .set_profile(rohc_profile::profile0x0002, true)
                                                                     .set_profile(rohc_profile::profile0x0004, true)}};

/// Dummy operator to avoid Valgrind warnings.
inline std::ostream& operator<<(std::ostream& os, const rohc_test_params& params)
{
  return os;
}

/// Helper class to verify the state of the PDCP entity when the order of the PDU's crypto processing
/// is non-deterministic.
inline void assert_pdcp_state_with_reordering(const pdcp_tx_state& st, const pdcp_tx_state& exp_st)
{
  FLUSH_AND_ASSERT_EQ(st.tx_next, exp_st.tx_next);
  FLUSH_AND_ASSERT_EQ(st.tx_trans, exp_st.tx_trans);
  FLUSH_AND_ASSERT_EQ(st.tx_trans_crypto, exp_st.tx_trans_crypto);
  FLUSH_AND_ASSERT_EQ(st.tx_next_ack, exp_st.tx_next_ack);
}

class mock_pdcp_metrics_notifier : public pdcp_metrics_notifier
{
  void report_metrics(const pdcp_metrics_container& metrics) override { metrics_list.push_back(metrics); }

public:
  std::vector<pdcp_metrics_container> metrics_list;
};

/// Mocking class of the surrounding layers invoked by the PDCP.
class pdcp_tx_test_frame : public pdcp_rx_status_provider,
                           public pdcp_tx_lower_notifier,
                           public pdcp_tx_upper_control_notifier,
                           public pdcp_tx_forward_notifier
{
public:
  std::queue<byte_buffer> pdu_queue;
  std::queue<byte_buffer> retx_queue;
  std::queue<byte_buffer> forwarding_queue;
  uint32_t                nof_max_count_reached = 0;
  uint32_t                nof_protocol_failure  = 0;
  uint32_t                nof_resume_required   = 0;
  std::queue<uint32_t>    sdu_discard_queue;

  // PDCP RX status provider.
  byte_buffer compile_status_report() final
  {
    // Build status report dummy to be picked by the TX entity
    byte_buffer buf = {};
    bit_encoder enc(buf);

    // Pack PDU header
    enc.pack(to_number(pdcp_dc_field::control), 1);
    enc.pack(to_number(pdcp_control_pdu_type::status_report), 3);
    enc.pack(0b0000, 4);

    // Pack something into FMC field
    enc.pack(0xc0cac01a, 32);

    // Pack some bitmap
    enc.pack(0xcafe, 16);

    return buf;
  }

  // PDCP TX upper layer control notifier
  void on_max_count_reached() final { nof_max_count_reached++; }
  void on_protocol_failure() final { nof_protocol_failure++; }
  void on_resume_required() final { nof_resume_required++; }

  // PDCP TX lower layer data notifier.
  void on_new_pdu(byte_buffer pdu, bool is_retx) final
  {
    if (is_retx) {
      retx_queue.push(std::move(pdu));
    } else {
      pdu_queue.push(std::move(pdu));
    }
  }

  void on_new_pdu(byte_buffer pdu, uint32_t pdcp_sn) override { forwarding_queue.push(std::move(pdu)); }

  void on_discard_pdu(uint32_t pdcp_sn) final { sdu_discard_queue.push(pdcp_sn); }
};

/// Fixture class for PDCP tests
/// It requires TEST_P() and INSTANTIATE_TEST_SUITE_P() to create/spawn tests for each supported SN size
class pdcp_tx_test_helper
{
public:
  pdcp_tx_test_helper(uint32_t            nof_crypto_threads_,
                      task_executor&      crypto_exec_,
                      manual_task_worker& dl_worker,
                      task_executor&      ctrl_exec_) :
    nof_crypto_threads(nof_crypto_threads_), worker(dl_worker), ctrl_exec(ctrl_exec_), crypto_exec(crypto_exec_)
  {
  }
  virtual ~pdcp_tx_test_helper() = default;

protected:
  /// Virtual function to be called just before creating the PDCP entity.
  /// This function provides an interface for config adjustments of selected testcases with different PDCP config.
  virtual void init_adjustments() {}

  /// \brief Initializes fixture according to size sequence number size
  /// \param sn_size_ size of the sequence number
  void init(std::tuple<pdcp_sn_size, unsigned, rohc_test_params> cfg_tuple,
            pdcp_rb_type                                         rb_type_      = pdcp_rb_type::drb,
            pdcp_rlc_mode                                        rlc_mode_     = pdcp_rlc_mode::am,
            pdcp_discard_timer                                   discard_timer = pdcp_discard_timer::ms10,
            pdcp_max_count max_count = {pdcp_tx_default_max_count_notify, pdcp_tx_default_max_count_hard})
  {
    logger.info("Creating PDCP TX ({} bit, NIA{}, NEA{}, {})",
                pdcp_sn_size_to_uint(std::get<pdcp_sn_size>(cfg_tuple)),
                std::get<unsigned>(cfg_tuple),
                std::get<unsigned>(cfg_tuple),
                std::get<rohc_test_params>(cfg_tuple).config);

    sn_size            = std::get<pdcp_sn_size>(cfg_tuple);
    algo               = std::get<unsigned>(cfg_tuple);
    header_compression = std::get<rohc_test_params>(cfg_tuple).config;
    pdu_hdr_len        = pdcp_data_pdu_header_size(sn_size); // Round up division

    // Set TX config
    config.sn_size                = sn_size;
    config.rb_type                = rb_type_;
    config.rlc_mode               = rlc_mode_;
    config.direction              = pdcp_security_direction::downlink;
    config.header_compression     = header_compression;
    config.discard_timer          = discard_timer;
    config.custom.max_count       = max_count;
    config.status_report_required = true;

    // RB_id and security domain
    rb_id_t rb_id;
    switch (rb_type_) {
      case pdcp_rb_type::srb:
        sec_cfg.domain = security::sec_domain::rrc;
        rb_id          = srb_id_t::srb1;
        break;
      case pdcp_rb_type::drb:
        sec_cfg.domain = security::sec_domain::up;
        rb_id          = drb_id_t::drb1;
        break;
    }

    // Set security keys
    sec_cfg.k_128_int = k_128_int;
    sec_cfg.k_128_enc = k_128_enc;

    // Set encription/integrity algorithms
    sec_cfg.integ_algo  = static_cast<security::integrity_algorithm>(std::get<unsigned>(cfg_tuple));
    sec_cfg.cipher_algo = static_cast<security::ciphering_algorithm>(std::get<unsigned>(cfg_tuple));

    // Allow for config adjustments
    init_adjustments();

    metrics_agg =
        std::make_unique<pdcp_metrics_aggregator>(0, rb_id, timer_duration{100}, &metrics_notif, worker, false);
    pdcp_rohc_factory = std::make_unique<rohc::dummy_rohc_factory>();
    // Create PDCP entity
    pdcp_tx = std::make_unique<pdcp_entity_tx>(0,
                                               rb_id,
                                               config,
                                               test_frame,
                                               test_frame,
                                               timer_factory{timers, worker},
                                               worker,
                                               ctrl_exec,
                                               crypto_exec,
                                               nof_crypto_threads,
                                               *pdcp_rohc_factory,
                                               *metrics_agg);
    pdcp_tx->set_status_provider(&test_frame);
    pdcp_tx->handle_desired_buffer_size_notification(20 * (1 << 20)); // 20 MBi in RLC buffer
  }

  /// \brief Gets expected PDU based on the COUNT being tested
  /// \param count COUNT being tested
  /// \param exp_pdu Expected PDU that is set to the correct test vector
  void get_expected_pdu(uint32_t count, byte_buffer& exp_pdu)
  {
    ASSERT_EQ(true, get_pdu_test_vector(sn_size, count, exp_pdu, algo));
  }

  /// \brief Helper to advance the timers
  /// \param nof_tick Number of ticks to advance timers
  void tick_all(uint32_t nof_ticks)
  {
    for (uint32_t i = 0; i < nof_ticks; i++) {
      timers.tick();
      worker.run_pending_tasks();
    }
  }

  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("TEST", false);

  const uint32_t      nof_crypto_threads;
  manual_task_worker& worker;
  task_executor&      ctrl_exec;
  task_executor&      crypto_exec;

  pdcp_sn_size               sn_size = {};
  unsigned                   algo    = {};
  std::optional<rohc_config> header_compression;
  uint32_t                   pdu_hdr_len;
  uint32_t                   mac_hdr_len = 4;
  pdcp_tx_config             config      = {};
  timer_manager              timers;
  pdcp_tx_test_frame         test_frame = {};

  uint32_t rlc_sdu_queue_size = 20 * (1 << 20);
  // Security configuration
  security::sec_128_as_config sec_cfg = {};

  // Default max COUNT
  const pdcp_max_count       default_max_count = {pdcp_tx_default_max_count_notify, pdcp_tx_default_max_count_hard};
  mock_pdcp_metrics_notifier metrics_notif;
  std::unique_ptr<pdcp_metrics_aggregator>  metrics_agg;
  std::unique_ptr<rohc::dummy_rohc_factory> pdcp_rohc_factory;
  std::unique_ptr<pdcp_entity_tx>           pdcp_tx;
};

struct pdcp_tx_default_crypto_workers {
  static constexpr uint32_t                                         nof_crypto_threads = 2;
  manual_task_worker                                                dl_worker{64};
  task_worker_pool<concurrent_queue_policy::lockfree_mpmc>          crypto_pool{"crypto", nof_crypto_threads, 128};
  task_worker_pool_executor<concurrent_queue_policy::lockfree_mpmc> crypto_exec{crypto_pool};
};

struct pdcp_tx_manual_crypto_workers {
  static constexpr uint32_t nof_crypto_threads  = 1;
  static constexpr uint32_t crypto_worker_qsize = 128;
  static constexpr uint32_t dl_worker_qsize     = 256;
  manual_task_worker        crypto_exec{crypto_worker_qsize, false, true};
  manual_task_worker        dl_worker{dl_worker_qsize, false, true};
};

/// Fixture class for PDCP tests
class pdcp_tx_test_helper_default_crypto : private pdcp_tx_default_crypto_workers, public pdcp_tx_test_helper
{
public:
  pdcp_tx_test_helper_default_crypto() :
    pdcp_tx_test_helper(pdcp_tx_default_crypto_workers::nof_crypto_threads,
                        pdcp_tx_default_crypto_workers::crypto_exec,
                        pdcp_tx_default_crypto_workers::dl_worker,
                        pdcp_tx_default_crypto_workers::dl_worker)
  {
  }

protected:
  void wait_pending_crypto() { crypto_pool.wait_pending_tasks(); }
};

class pdcp_tx_test_helper_manual_crypto : private pdcp_tx_manual_crypto_workers, public pdcp_tx_test_helper
{
public:
  pdcp_tx_test_helper_manual_crypto() :
    pdcp_tx_test_helper(pdcp_tx_manual_crypto_workers::nof_crypto_threads,
                        pdcp_tx_manual_crypto_workers::crypto_exec,
                        pdcp_tx_manual_crypto_workers::dl_worker,
                        pdcp_tx_manual_crypto_workers::dl_worker)
  {
  }

protected:
  using pdcp_tx_manual_crypto_workers::crypto_worker_qsize;
  using pdcp_tx_manual_crypto_workers::dl_worker_qsize;

  void wait_pending_crypto() { pdcp_tx_manual_crypto_workers::crypto_exec.run_pending_tasks(); }
  void wait_one_crypto_task() { pdcp_tx_manual_crypto_workers::crypto_exec.try_run_next(); }
  void wait_one_dl_worker_task() { dl_worker.try_run_next(); }
  void wait_pending_dl() { dl_worker.run_pending_tasks(); }
};

struct pdcp_tx_separate_ctrl_workers {
  static constexpr uint32_t nof_crypto_threads  = 1;
  static constexpr uint32_t crypto_worker_qsize = 4;
  static constexpr uint32_t dl_worker_qsize     = 4;
  manual_task_worker        crypto_exec{crypto_worker_qsize, false, true};
  manual_task_worker        dl_worker{dl_worker_qsize, false, true};
  manual_task_worker        ctrl_worker{128};
};

class pdcp_tx_test_helper_separate_ctrl_crypto : private pdcp_tx_separate_ctrl_workers, public pdcp_tx_test_helper
{
public:
  pdcp_tx_test_helper_separate_ctrl_crypto() :
    pdcp_tx_test_helper(pdcp_tx_separate_ctrl_workers::nof_crypto_threads,
                        pdcp_tx_separate_ctrl_workers::crypto_exec,
                        pdcp_tx_separate_ctrl_workers::dl_worker,
                        pdcp_tx_separate_ctrl_workers::ctrl_worker)
  {
  }

protected:
  using pdcp_tx_separate_ctrl_workers::crypto_worker_qsize;
  using pdcp_tx_separate_ctrl_workers::ctrl_worker;
  using pdcp_tx_separate_ctrl_workers::dl_worker_qsize;

  void wait_one_crypto_task() { pdcp_tx_separate_ctrl_workers::crypto_exec.try_run_next(); }
  void wait_one_dl_task() { pdcp_tx_separate_ctrl_workers::dl_worker.try_run_next(); }
  void wait_pending_dl() { pdcp_tx_separate_ctrl_workers::dl_worker.run_pending_tasks(); }
};
} // namespace ocudu
