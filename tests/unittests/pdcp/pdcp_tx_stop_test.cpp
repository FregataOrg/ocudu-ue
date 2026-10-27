// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pdcp_tx_stop_test.h"
#include "pdcp_test_vectors.h"
#include "ocudu/pdcp/pdcp_config.h"
#include "ocudu/support/test_utils.h"
#include <gtest/gtest.h>

using namespace ocudu;

/// \brief Test correct creation of PDCP TX  entity
TEST_P(pdcp_tx_stop_test, stop_when_there_are_no_pending_pdus)
{
  init(GetParam());
  ocudu::test_delimit_logger delimiter("Normal stop test. SN_SIZE={} ", sn_size);

  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  // Check await tx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();

  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  pdcp_tx->stop();

  // Flush the UE executor so the deferred pending_crypto.set() runs.
  worker.run_pending_tasks();

  // Awaitable is now set.
  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

/// \brief Test correct packing of PDCP data PDU headers
TEST_P(pdcp_tx_stop_test, stop_when_there_are_pending_pdus)
{
  init(GetParam());
  ocudu::test_delimit_logger delimiter("Normal stop test. SN_SIZE={} ", sn_size);

  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  // Push SDUs to entity, but don't run crypto executor.
  byte_buffer test_sdu1 = byte_buffer::create(sdu1).value();
  pdcp_tx->handle_sdu(std::move(test_sdu1));

  byte_buffer test_sdu2 = byte_buffer::create(sdu2).value();
  pdcp_tx->handle_sdu(std::move(test_sdu2));

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();

  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  pdcp_tx->stop();

  // Awaitable is not set yet. Flushing the crypto and UL workers
  // tasks are required for the waitable to be set.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Process one PDU, one more remains in the queue.
  wait_one_crypto_task();
  worker.run_pending_tasks();

  // Token count should be 1 still, double check flag is not set.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Process second PDU in the crypto engine.
  wait_one_crypto_task();

  // Awaitable is not set yet. The UL worker still requires to be flushed.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  worker.run_pending_tasks();

  // Awaitable is now set.
  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

/// \brief Test correct functioning when crypto engine drops PDUs
///
/// This test will:
/// 1. Push SDUs until the crypto executor queue is full and an SDU is dropped. This will cause a dropped SN.
/// 2. Run the crypto executor. This will flush the SDUs up to the lost one.
/// 3. Start pushing SDUs. These will stall awaiting for the lost SDU.
/// 4. Run the timers. The crypto reordering timer will expire and flush the stalled SDUs.
/// 5. Check SDU processing is back to normal.
TEST_P(pdcp_tx_stop_test, full_crypto_engine_does_not_stall)
{
  init(GetParam(), pdcp_rb_type::drb, pdcp_rlc_mode::am, pdcp_discard_timer::infinity);
  ocudu::test_delimit_logger delimiter("Full crypto engine does not stall. SN_SIZE={} ", sn_size);

  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  // Push SDUs to entity, but don't run crypto executor.
  for (uint32_t count = 0; count < crypto_worker_qsize; count++) {
    byte_buffer test_sdu1 = byte_buffer::create(sdu1).value();
    pdcp_tx->handle_sdu(std::move(test_sdu1));
  }

  // This PDU should be dropped.
  byte_buffer dropped_sdu = byte_buffer::create(sdu1).value();
  pdcp_tx->handle_sdu(std::move(dropped_sdu));

  {
    pdcp_tx_metrics_container m = pdcp_tx->get_metrics_and_reset();
    FLUSH_AND_ASSERT_EQ(m.num_dropped_sdus, 1);
  }
  // Empty the crypto and DL worker queues.
  wait_pending_crypto();
  wait_pending_dl();

  {
    pdcp_tx_metrics_container m = pdcp_tx->get_metrics_and_reset();
    FLUSH_AND_ASSERT_EQ(m.num_pdus, crypto_worker_qsize);
  }

  // Send PDUs again. This should stalls, waiting for the lost PDU.
  for (uint32_t count = 0; count < crypto_worker_qsize; count++) {
    byte_buffer test_sdu1 = byte_buffer::create(sdu1).value();
    pdcp_tx->handle_sdu(std::move(test_sdu1));
  }
  wait_pending_crypto();
  wait_pending_dl();
  {
    pdcp_tx_metrics_container m = pdcp_tx->get_metrics_and_reset();
    logger.error("{}", m);
    FLUSH_AND_ASSERT_EQ(m.num_pdus, 0);
  }

  tick_all(pdcp_tx_crypto_reordering_timeout_ms);
  {
    pdcp_tx_metrics_container m = pdcp_tx->get_metrics_and_reset();
    logger.error("{}", m);
    FLUSH_AND_ASSERT_EQ(m.num_pdus, 128);
  }

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();

  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  for (uint32_t count = 0; count < crypto_worker_qsize; count++) {
    wait_one_crypto_task();
    wait_one_dl_worker_task();
  }

  pdcp_tx->stop();

  // Flush the UE executor so the deferred pending_crypto.set() runs.
  worker.run_pending_tasks();

  // Awaitable is now set.
  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

/// \brief Test correct functioning when DL worker drops PDUs
TEST_P(pdcp_tx_stop_test, full_dl_worker_does_not_stall)
{
  init(GetParam());
  ocudu::test_delimit_logger delimiter("Full DL worker does not stall. SN_SIZE={} ", sn_size);

  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  // Push SDUs to entity, but don't run crypto executor.
  for (uint32_t count = 0; count < dl_worker_qsize; count++) {
    byte_buffer test_sdu1 = byte_buffer::create(sdu1).value();
    pdcp_tx->handle_sdu(std::move(test_sdu1));
    wait_one_crypto_task();
  }
  byte_buffer test_sdu1 = byte_buffer::create(sdu1).value();
  pdcp_tx->handle_sdu(std::move(test_sdu1));
  wait_one_crypto_task();

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();

  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  wait_pending_dl();

  pdcp_tx->stop();

  // Flush the UE executor so the deferred pending_crypto.set() runs.
  worker.run_pending_tasks();

  // Awaitable is now set.
  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

/// Verifies that set_once() dispatches pending_crypto.set() to the ctrl executor, not the DL executor.
/// When the DL task returns the last token, the awaitable must only be set after the ctrl executor runs.
/// Without the fix (direct set() in return_token), the awaitable would be set during the DL task,
/// causing the ASSERT_FALSE below to fail.
TEST_P(pdcp_tx_stop_separate_ctrl_test, set_once_dispatches_to_ctrl_exec_when_token_returned_in_ue_exec)
{
  init(GetParam());
  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Push one SDU. One crypto token is now in-flight.
  pdcp_tx->handle_sdu(byte_buffer::create(sdu1).value());

  // Stop before crypto completes - sentinel removed, the PDU token is now the only outstanding one.
  pdcp_tx->stop();

  // Run crypto - dispatches result back to the DL executor.
  wait_one_crypto_task();

  // Token is in the DL executor queue (inside the continuation lambda). Not yet returned.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Run the DL task. Token is returned here, triggering set_once().
  // set_once() must dispatch pending_crypto.set() to the ctrl executor, not call it directly.
  wait_one_dl_task();

  // Ctrl executor has not run yet - awaitable must not be set.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Run ctrl executor - pending_crypto.set() fires.
  ctrl_worker.run_pending_tasks();

  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

/// When the DL executor queue is full, the last crypto token is returned in the crypto executor.
/// set_once() must dispatch pending_crypto.set() to the ctrl executor (separate from DL),
/// so the awaitable is not set until ctrl runs, regardless of the DL executor state.
TEST_P(pdcp_tx_stop_separate_ctrl_test, set_once_dispatches_to_ctrl_exec_when_token_returned_in_crypto_exec)
{
  init(GetParam());
  pdcp_tx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  manual_event_flag& awaitable = pdcp_tx->crypto_awaitable();
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Push one SDU. One crypto token is now in-flight.
  pdcp_tx->handle_sdu(byte_buffer::create(sdu1).value());

  // Stop before crypto completes - sentinel removed, the PDU token is now the only outstanding one.
  pdcp_tx->stop();

  // Fill the DL executor queue with dummy tasks so the crypto dispatch back to DL will fail.
  for (uint32_t i = 0; i < dl_worker_qsize; ++i) {
    ASSERT_TRUE(worker.defer([] {}));
  }

  // Run crypto. The dispatch to DL fails (queue full), so the token is returned in the crypto
  // executor. This is the last token, so set_once() fires and must dispatch to the ctrl executor.
  wait_one_crypto_task();

  // Ctrl has not run yet - awaitable must not be set.
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Drain the DL dummy tasks - awaitable still not set (set_once went to ctrl, not DL).
  wait_pending_dl();
  FLUSH_AND_ASSERT_FALSE(awaitable.is_set());

  // Run ctrl executor - pending_crypto.set() fires.
  ctrl_worker.run_pending_tasks();

  FLUSH_AND_ASSERT_TRUE(awaitable.is_set());
}

///////////////////////////////////////////////////////////////////
// Finally, instantiate all testcases for each supported SN size //
///////////////////////////////////////////////////////////////////
static std::string
test_param_info_to_string(const ::testing::TestParamInfo<std::tuple<pdcp_sn_size, unsigned, rohc_test_params>>& info)
{
  fmt::memory_buffer buffer;
  fmt::format_to(std::back_inserter(buffer),
                 "{}bit_nia{}_nea{}_{}",
                 pdcp_sn_size_to_uint(std::get<pdcp_sn_size>(info.param)),
                 std::get<unsigned>(info.param),
                 std::get<unsigned>(info.param),
                 std::get<rohc_test_params>(info.param).name);
  return fmt::to_string(buffer);
}

INSTANTIATE_TEST_SUITE_P(
    pdcp_tx_stop_test_all_sn_sizes,
    pdcp_tx_stop_test,
    ::testing::Combine(::testing::Values(pdcp_sn_size::size12bits, pdcp_sn_size::size18bits),
                       ::testing::Values(1, 2, 3),
                       ::testing::Values(cfg_rohc_disabled, cfg_rohc_uncompressed, cfg_rohc_compressed)),
    test_param_info_to_string);

INSTANTIATE_TEST_SUITE_P(pdcp_tx_stop_separate_ctrl_test_all,
                         pdcp_tx_stop_separate_ctrl_test,
                         ::testing::Combine(::testing::Values(pdcp_sn_size::size12bits),
                                            ::testing::Values(1),
                                            ::testing::Values(cfg_rohc_disabled)),
                         test_param_info_to_string);

int main(int argc, char** argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
