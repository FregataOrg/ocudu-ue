// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Hardware-accelerated PUSCH decoder unit test.
///
/// Checks that the decoder never waits for the hardware accelerator when it has a task executor. The accelerator is a
/// fake that reports a configurable number of pending results before returning a valid code block.

#include "../../../../support/task_executor_test_doubles.h"
#include "pusch_decoder_notifier_spy.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec_factory.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc.h"
#include "ocudu/phy/upper/channel_processors/pusch/factories.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_decoder_buffer.h"
#include "ocudu/phy/upper/rx_buffer_pool.h"
#include "ocudu/phy/upper/unique_rx_buffer.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

/// Transport block size in bytes. A single code block with CRC16.
constexpr unsigned tbs_bytes = 64;
/// Size of the CRC16 in bytes.
constexpr unsigned crc16_bytes = 2;
/// Number of channel symbols carrying the transport block.
constexpr unsigned nof_ch_symbols = 1200;
/// Modulation scheme of the transport block.
constexpr modulation_scheme modulation = modulation_scheme::QPSK;

/// Hardware accelerator state shared between the fake decoders and the test.
struct fake_accelerator_state {
  /// Packed code block message returned by every dequeue: the transport block followed by its CRC16.
  std::vector<uint8_t> message;
  /// Number of dequeue attempts reporting a pending result before each code block is ready.
  unsigned nof_pending_dequeues = 0;
  /// Indicates whether the decoders use an external HARQ buffer.
  bool external_harq = true;
  /// Total number of dequeue attempts.
  unsigned nof_dequeue_attempts = 0;
  /// Number of decoders created by the factory.
  unsigned nof_decoders = 0;
};

/// Fake hardware-accelerated PUSCH decoder.
class fake_hw_decoder : public hal::hw_accelerator_pusch_dec
{
public:
  explicit fake_hw_decoder(fake_accelerator_state& state_) : state(state_) {}

  bool enqueue_operation(span<const int8_t> /**/, span<const int8_t> /**/, unsigned /**/) override
  {
    pending = state.nof_pending_dequeues;
    return true;
  }

  bool dequeue_operation(span<uint8_t> data, span<int8_t> /**/, unsigned /**/) override
  {
    ++state.nof_dequeue_attempts;
    if (pending > 0) {
      --pending;
      return false;
    }
    std::copy(state.message.begin(), state.message.end(), data.begin());
    return true;
  }

  void reserve_queue() override {}

  void free_queue() override {}

  void configure_operation(const hal::hw_pusch_decoder_configuration& /**/, unsigned /**/) override {}

  void read_operation_outputs(hal::hw_pusch_decoder_outputs& out, unsigned /**/, unsigned /**/) override
  {
    out.CRC_pass            = true;
    out.nof_ldpc_iterations = 1;
  }

  void free_harq_context_entry(unsigned /**/) override {}

  bool is_harq_external() const override { return state.external_harq; }

private:
  fake_accelerator_state& state;
  unsigned                pending = 0;
};

/// Factory of fake hardware-accelerated PUSCH decoders.
class fake_hw_decoder_factory : public hal::hw_accelerator_pusch_dec_factory
{
public:
  explicit fake_hw_decoder_factory(fake_accelerator_state& state_) : state(state_) {}

  std::unique_ptr<hal::hw_accelerator_pusch_dec> create() override
  {
    ++state.nof_decoders;
    return std::make_unique<fake_hw_decoder>(state);
  }

private:
  fake_accelerator_state& state;
};

/// Test parameters: number of pending dequeues before each code block is ready and external HARQ flag.
using test_params = std::tuple<unsigned, bool>;

class PuschDecoderHwFixture : public ::testing::TestWithParam<test_params>
{
protected:
  void SetUp() override
  {
    state.nof_pending_dequeues = std::get<0>(GetParam());
    state.external_harq        = std::get<1>(GetParam());

    // Random transport block followed by its CRC16, as the hardware writes it in the code block message.
    std::mt19937 rgen(1234);
    transport_block.resize(tbs_bytes);
    std::generate(transport_block.begin(), transport_block.end(), [&rgen]() { return rgen() & 0xff; });
    std::shared_ptr<crc_calculator_factory> crc_factory = create_crc_calculator_factory_sw("auto");
    ASSERT_NE(crc_factory, nullptr);
    std::unique_ptr<crc_calculator> crc16 = crc_factory->create(crc_generator_poly::CRC16);
    crc_calculator_checksum_t       crc   = crc16->calculate_byte(transport_block);
    state.message                         = transport_block;
    state.message.push_back(static_cast<uint8_t>(crc >> 8));
    state.message.push_back(static_cast<uint8_t>(crc & 0xff));
    ASSERT_EQ(state.message.size(), tbs_bytes + crc16_bytes);

    hw_factory = std::make_shared<fake_hw_decoder_factory>(state);

    rx_buffer_pool_config pool_config = {.max_codeblock_size   = ldpc::MAX_CODEBLOCK_SIZE,
                                         .nof_buffers          = 4,
                                         .nof_codeblocks       = 4,
                                         .expire_timeout_slots = 10,
                                         .external_soft_bits   = state.external_harq};
    rx_pool                           = create_rx_buffer_pool(pool_config);
    ASSERT_NE(rx_pool, nullptr);
  }

  /// Creates a decoder factory with \c nof_hw_decoders hardware decoders and the given executor \c dec_executor.
  std::shared_ptr<pusch_decoder_factory> create_factory(unsigned nof_hw_decoders, task_executor* dec_executor)
  {
    std::shared_ptr<crc_calculator_factory> crc_factory = create_crc_calculator_factory_sw("auto");
    pusch_decoder_factory_hw_configuration  config;
    config.segmenter_factory         = create_ldpc_segmenter_rx_factory_sw();
    config.crc_factory               = crc_factory;
    config.hw_decoder_factory        = hw_factory;
    config.nof_pusch_decoder_threads = nof_hw_decoders;
    config.executor                  = dec_executor;
    return create_pusch_decoder_factory_hw(config);
  }

  /// Feeds a transport block worth of soft bits to \c decoder.
  void start_decoding(pusch_decoder& decoder, unsigned harq_id, span<uint8_t> data, pusch_decoder_notifier_spy& spy)
  {
    unique_rx_buffer buffer = rx_pool->get_pool().reserve({}, trx_buffer_identifier(to_rnti(0x4601), harq_id), 1, true);
    ASSERT_TRUE(buffer.is_valid());

    pusch_decoder::configuration cfg;
    cfg.base_graph = ldpc_base_graph_type::BG2;
    cfg.mod        = modulation;
    cfg.nof_layers = 1;

    pusch_decoder_buffer& decoder_buffer = decoder.new_data(data, std::move(buffer), spy, cfg);

    std::vector<log_likelihood_ratio> llrs(nof_ch_symbols * get_bits_per_symbol(modulation), 1);
    decoder_buffer.on_new_softbits(llrs);
    decoder_buffer.on_end_softbits();
  }

  /// Checks that \c spy received one successful notification and \c data matches the transport block.
  void check_result(const pusch_decoder_notifier_spy& spy, span<const uint8_t> data) const
  {
    ASSERT_EQ(spy.get_entries().size(), 1);
    EXPECT_TRUE(spy.get_entries().front().tb_crc_ok);
    EXPECT_EQ(spy.get_entries().front().nof_codeblocks_total, 1);
    EXPECT_TRUE(std::equal(data.begin(), data.end(), transport_block.begin(), transport_block.end()));
  }

  fake_accelerator_state                     state;
  std::vector<uint8_t>                       transport_block;
  std::shared_ptr<fake_hw_decoder_factory>   hw_factory;
  std::unique_ptr<rx_buffer_pool_controller> rx_pool;
  manual_task_worker_always_enqueue_tasks    executor{64};
};

} // namespace

// With an executor, each deferred task makes a single dequeue attempt and yields while the result is pending.
TEST_P(PuschDecoderHwFixture, DequeueNeverBlocks)
{
  std::shared_ptr<pusch_decoder_factory> factory = create_factory(1, &executor);
  std::unique_ptr<pusch_decoder>         decoder = factory->create();
  ASSERT_NE(decoder, nullptr);

  std::vector<uint8_t>       data(tbs_bytes);
  pusch_decoder_notifier_spy spy;
  start_decoding(*decoder, 0, data, spy);

  // Nothing runs in the calling thread.
  ASSERT_TRUE(spy.get_entries().empty());
  ASSERT_EQ(state.nof_dequeue_attempts, 0);

  // The first task enqueues and retries the dequeue once in the same call. Every later task makes a single attempt.
  unsigned nof_tasks = 0;
  while (spy.get_entries().empty()) {
    unsigned attempts_before = state.nof_dequeue_attempts;
    ASSERT_TRUE(executor.try_run_next());
    unsigned max_attempts = (nof_tasks == 0) ? 2 : 1;
    ++nof_tasks;
    ASSERT_GE(state.nof_dequeue_attempts, attempts_before + 1);
    ASSERT_LE(state.nof_dequeue_attempts, attempts_before + max_attempts);
  }

  EXPECT_EQ(state.nof_dequeue_attempts, state.nof_pending_dequeues + 1);
  EXPECT_EQ(nof_tasks, std::max(1U, state.nof_pending_dequeues));
  EXPECT_FALSE(executor.has_pending_tasks());
  check_result(spy, data);
}

// Without an executor, the decoding completes in the calling thread.
TEST_P(PuschDecoderHwFixture, SynchronousWithoutExecutor)
{
  std::shared_ptr<pusch_decoder_factory> factory = create_factory(1, nullptr);
  std::unique_ptr<pusch_decoder>         decoder = factory->create();
  ASSERT_NE(decoder, nullptr);

  std::vector<uint8_t>       data(tbs_bytes);
  pusch_decoder_notifier_spy spy;
  start_decoding(*decoder, 0, data, spy);

  EXPECT_EQ(state.nof_dequeue_attempts, state.nof_pending_dequeues + 1);
  check_result(spy, data);
}

// If the executor rejects the task, the decoding completes in the calling thread.
TEST_P(PuschDecoderHwFixture, SynchronousWhenExecutorRejects)
{
  executor.stop();
  std::shared_ptr<pusch_decoder_factory> factory = create_factory(1, &executor);
  std::unique_ptr<pusch_decoder>         decoder = factory->create();
  ASSERT_NE(decoder, nullptr);

  std::vector<uint8_t>       data(tbs_bytes);
  pusch_decoder_notifier_spy spy;
  start_decoding(*decoder, 0, data, spy);

  check_result(spy, data);
}

// With more transport blocks in flight than hardware decoders, the waiting transport block yields until a hardware
// decoder is free and does not fail.
TEST_P(PuschDecoderHwFixture, WaitsForFreeHardwareDecoder)
{
  std::shared_ptr<pusch_decoder_factory> factory = create_factory(1, &executor);
  ASSERT_EQ(state.nof_decoders, 1);
  std::unique_ptr<pusch_decoder> decoder_0 = factory->create();
  std::unique_ptr<pusch_decoder> decoder_1 = factory->create();
  ASSERT_NE(decoder_0, nullptr);
  ASSERT_NE(decoder_1, nullptr);

  std::vector<uint8_t>       data_0(tbs_bytes);
  std::vector<uint8_t>       data_1(tbs_bytes);
  pusch_decoder_notifier_spy spy_0;
  pusch_decoder_notifier_spy spy_1;
  start_decoding(*decoder_0, 0, data_0, spy_0);
  start_decoding(*decoder_1, 1, data_1, spy_1);

  // The second transport block cannot complete before the first one returns the hardware decoder.
  while (spy_0.get_entries().empty()) {
    ASSERT_TRUE(executor.try_run_next());
    ASSERT_TRUE(spy_1.get_entries().empty());
  }
  while (spy_1.get_entries().empty()) {
    ASSERT_TRUE(executor.try_run_next());
  }

  EXPECT_EQ(state.nof_decoders, 1);
  check_result(spy_0, data_0);
  check_result(spy_1, data_1);
}

INSTANTIATE_TEST_SUITE_P(PuschDecoderHw,
                         PuschDecoderHwFixture,
                         ::testing::Combine(::testing::Values(0U, 1U, 5U), ::testing::Bool()));
