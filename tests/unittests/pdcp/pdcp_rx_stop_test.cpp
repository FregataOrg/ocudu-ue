// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pdcp_rx_stop_test.h"
#include "ocudu/support/test_utils.h"
#include <gtest/gtest.h>

using namespace ocudu;

/// Test stopping PDCP RX entities when no PDUs are present.
TEST_P(pdcp_rx_stop_test, stop_when_there_are_no_pending_pdus)
{
  set_sn_size(std::get<pdcp_sn_size>(GetParam()));
  set_algo(std::get<unsigned>(GetParam()));
  set_header_compression(std::get<rohc_test_params>(GetParam()).config);
  init();
  ocudu::test_delimit_logger delimiter("Normal stop test. SN_SIZE={} ", config.sn_size);

  pdcp_rx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_rx->crypto_awaitable();

  ASSERT_FALSE(awaitable.is_set());

  pdcp_rx->stop();

  // Flush the UE executor so the deferred pending_crypto.set() runs.
  worker.run_pending_tasks();

  // Awaitable is now set.
  ASSERT_TRUE(awaitable.is_set());
}

/// Test stopping PDCP RX entities when PDUs are present.
TEST_P(pdcp_rx_stop_test, stop_when_there_are_pending_pdus)
{
  set_sn_size(std::get<pdcp_sn_size>(GetParam()));
  set_algo(std::get<unsigned>(GetParam()));
  set_header_compression(std::get<rohc_test_params>(GetParam()).config);
  init();
  ocudu::test_delimit_logger delimiter("Normal stop test. SN_SIZE={} ", config.sn_size);

  pdcp_rx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  uint32_t count = 0;

  // Generate test PDUs.
  byte_buffer test_pdu1;
  get_test_pdu(count, test_pdu1);
  byte_buffer test_pdu2;
  get_test_pdu(count + 1, test_pdu2);

  // Set PDCP state.
  pdcp_rx_state init_state = {.rx_next = count, .rx_deliv = count, .rx_reord = 0};
  pdcp_rx->set_state(init_state);

  // Handle PDUs, but don't run the crypto worker
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu1)).value());
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu2)).value());

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_rx->crypto_awaitable();

  ASSERT_FALSE(awaitable.is_set());

  pdcp_rx->stop();

  // Awaitable is not set yet. Flushing the crypto and UL workers
  // tasks are required for the waitable to be set.
  ASSERT_FALSE(awaitable.is_set());

  // Process one PDU, one more remains in the queue.
  wait_one_crypto_task();
  worker.run_pending_tasks();

  // Token count should be 1 still, double check flag is not set.
  ASSERT_FALSE(awaitable.is_set());

  // Process second PDU in the crypto engine.
  wait_one_crypto_task();

  // Awaitable is not set yet. The UL worker still requires to be flushed.
  ASSERT_FALSE(awaitable.is_set());

  worker.run_pending_tasks();

  // Awaitable is now set.
  ASSERT_TRUE(awaitable.is_set());
}

/// Test stopping PDCP RX entities when PDUs are present.
TEST_P(pdcp_rx_stop_test, stop_when_integrity_failed)
{
  set_sn_size(std::get<pdcp_sn_size>(GetParam()));
  set_algo(std::get<unsigned>(GetParam()));
  set_header_compression(std::get<rohc_test_params>(GetParam()).config);
  init();
  ocudu::test_delimit_logger delimiter("Normal stop test. SN_SIZE={} ", config.sn_size);

  pdcp_rx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  uint32_t count = 0;

  // Generate test PDUs.
  byte_buffer test_pdu1;
  get_test_pdu(count, test_pdu1);
  byte_buffer test_pdu2;
  get_test_pdu(count + 1, test_pdu2);

  ASSERT_TRUE(test_pdu2.append(0)); // mess up MAC-I

  // Set PDCP state.
  pdcp_rx_state init_state = {.rx_next = count, .rx_deliv = count, .rx_reord = 0};
  pdcp_rx->set_state(init_state);

  // Handle PDUs, but don't run the crypto worker
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu1)).value());
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu2)).value());

  // Check await rx crypto flag is not set.
  manual_event_flag& awaitable = pdcp_rx->crypto_awaitable();

  ASSERT_FALSE(awaitable.is_set());

  pdcp_rx->stop();

  // Awaitable is not set yet. Flushing the crypto and UL workers
  // tasks are required for the waitable to be set.
  ASSERT_FALSE(awaitable.is_set());

  wait_pending_crypto();

  // Awaitable is not set yet. The UL worker still requires to be flushed.
  ASSERT_FALSE(awaitable.is_set());

  worker.run_pending_tasks();

  // Awaitable is now set.
  ASSERT_TRUE(awaitable.is_set());
}

/// Verifies that set_once() dispatches pending_crypto.set() to the ctrl executor, not the UL executor.
/// When the UL task returns the last token, the awaitable must only be set after the ctrl executor runs.
/// Without the fix (direct set() in return_token), the awaitable would be set during the UL task,
/// causing the ASSERT_FALSE below to fail.
TEST_P(pdcp_rx_stop_separate_ctrl_test, set_once_dispatches_to_ctrl_exec_when_token_returned_in_ue_exec)
{
  set_sn_size(std::get<pdcp_sn_size>(GetParam()));
  set_algo(std::get<unsigned>(GetParam()));
  set_header_compression(std::get<rohc_test_params>(GetParam()).config);
  init();

  pdcp_rx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  uint32_t    count = 0;
  byte_buffer test_pdu;
  get_test_pdu(count, test_pdu);
  pdcp_rx_state init_state = {.rx_next = count, .rx_deliv = count, .rx_reord = 0};
  pdcp_rx->set_state(init_state);

  // Push one PDU. One crypto token is now in-flight.
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu)).value());

  // Stop before crypto completes - sentinel removed, the PDU token is now the only outstanding one.
  pdcp_rx->stop();

  manual_event_flag& awaitable = pdcp_rx->crypto_awaitable();
  ASSERT_FALSE(awaitable.is_set());

  // Run crypto - dispatches result back to the UL executor.
  wait_one_crypto_task();

  // Token is in the UL executor queue (inside the continuation lambda). Not yet returned.
  ASSERT_FALSE(awaitable.is_set());

  // Run the UL task. Token is returned here, triggering set_once().
  // set_once() must dispatch pending_crypto.set() to the ctrl executor, not call it directly.
  wait_one_ul_task();

  // Ctrl executor has not run yet - awaitable must not be set.
  ASSERT_FALSE(awaitable.is_set());

  // Run ctrl executor - pending_crypto.set() fires.
  ctrl_worker.run_pending_tasks();

  ASSERT_TRUE(awaitable.is_set());
}

/// When the UL executor queue is full, the last crypto token is returned in the crypto executor.
/// set_once() must dispatch pending_crypto.set() to the ctrl executor (separate from UL),
/// so the awaitable is not set until ctrl runs, regardless of the UL executor state.
TEST_P(pdcp_rx_stop_separate_ctrl_test, set_once_dispatches_to_ctrl_exec_when_token_returned_in_crypto_exec)
{
  set_sn_size(std::get<pdcp_sn_size>(GetParam()));
  set_algo(std::get<unsigned>(GetParam()));
  set_header_compression(std::get<rohc_test_params>(GetParam()).config);
  init();

  pdcp_rx->configure_security(sec_cfg, security::integrity_enabled::on, security::ciphering_enabled::on);

  uint32_t    count = 0;
  byte_buffer test_pdu;
  get_test_pdu(count, test_pdu);
  pdcp_rx_state init_state = {.rx_next = count, .rx_deliv = count, .rx_reord = 0};
  pdcp_rx->set_state(init_state);

  // Push one PDU. One crypto token is now in-flight.
  pdcp_rx->handle_pdu(byte_buffer_chain::create(std::move(test_pdu)).value());

  // Stop before crypto completes - sentinel removed, the PDU token is now the only outstanding one.
  pdcp_rx->stop();

  // Fill the UL executor queue with dummy tasks so the crypto dispatch back to UL will fail.
  for (uint32_t i = 0; i < ul_worker_qsize; ++i) {
    ASSERT_TRUE(worker.defer([] {}));
  }

  manual_event_flag& awaitable = pdcp_rx->crypto_awaitable();
  ASSERT_FALSE(awaitable.is_set());

  // Run crypto. The dispatch to UL fails (queue full), so the token is returned in the crypto
  // executor. This is the last token, so set_once() fires and must dispatch to the ctrl executor.
  wait_one_crypto_task();

  // Ctrl has not run yet - awaitable must not be set.
  ASSERT_FALSE(awaitable.is_set());

  // Drain the UL dummy tasks - awaitable still not set (set_once went to ctrl, not UL).
  wait_pending_ul();
  ASSERT_FALSE(awaitable.is_set());

  // Run ctrl executor - pending_crypto.set() fires.
  ctrl_worker.run_pending_tasks();

  ASSERT_TRUE(awaitable.is_set());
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
    pdcp_rx_stop_test_all_variants,
    pdcp_rx_stop_test,
    ::testing::Combine(::testing::Values(pdcp_sn_size::size12bits, pdcp_sn_size::size18bits),
                       ::testing::Values(1, 2, 3),
                       ::testing::Values(cfg_rohc_disabled, cfg_rohc_uncompressed, cfg_rohc_compressed)),
    test_param_info_to_string);

INSTANTIATE_TEST_SUITE_P(pdcp_rx_stop_separate_ctrl_test_all,
                         pdcp_rx_stop_separate_ctrl_test,
                         ::testing::Combine(::testing::Values(pdcp_sn_size::size12bits),
                                            ::testing::Values(1),
                                            ::testing::Values(cfg_rohc_disabled)),
                         test_param_info_to_string);

int main(int argc, char** argv)
{
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}
