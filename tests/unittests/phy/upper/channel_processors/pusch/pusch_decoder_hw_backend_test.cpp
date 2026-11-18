// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit test of the PUSCH decoder that submits code blocks to a shared hardware decoder backend.
///
/// A fake backend stores the code block requests. The test completes them in a chosen order with the expected decoded
/// bits.

#include "../../../../support/task_executor_test_doubles.h"
#include "pusch_decoder_notifier_spy.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec_backend.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/ldpc/ldpc.h"
#include "ocudu/phy/upper/channel_processors/pusch/factories.h"
#include "ocudu/phy/upper/channel_processors/pusch/pusch_decoder_buffer.h"
#include "ocudu/phy/upper/rx_buffer_pool.h"
#include "ocudu/phy/upper/unique_rx_buffer.h"
#include <gtest/gtest.h>
#include <map>
#include <random>

using namespace ocudu;

namespace {

/// Transport block size in bytes. Two code blocks with base graph 1.
constexpr unsigned tbs_bytes = 2000;
/// Number of channel symbols carrying the transport block.
constexpr unsigned nof_ch_symbols = 16000;
/// Modulation scheme of the transport block.
constexpr modulation_scheme modulation = modulation_scheme::QPSK;
/// Number of LDPC iterations reported by the fake backend.
constexpr unsigned nof_iterations = 3;

/// Fake shared backend that stores the requests.
class fake_backend : public hal::hw_accelerator_pusch_dec_backend
{
public:
  bool submit(hal::hw_pusch_decoder_cb_request&& request) override
  {
    if (reject) {
      return false;
    }
    requests.push_back(std::move(request));
    return true;
  }

  bool is_harq_external() const override { return true; }

  void free_harq_context_entry(unsigned absolute_cb_id) override { freed_ids.push_back(absolute_cb_id); }

  std::unique_ptr<hal::hw_pusch_decoder_softbits_buffer> create_softbits_buffer(unsigned nof_bytes) override
  {
    /// Soft bit buffer in host memory.
    class host_buffer : public hal::hw_pusch_decoder_softbits_buffer
    {
    public:
      explicit host_buffer(unsigned size) : buffer(size) {}
      span<int8_t> get() override { return buffer; }

    private:
      std::vector<int8_t> buffer;
    };
    return std::make_unique<host_buffer>(nof_bytes);
  }

  /// Rejects all the submissions if \c true.
  bool reject = false;
  /// Submitted requests.
  std::vector<hal::hw_pusch_decoder_cb_request> requests;
  /// Freed HARQ context entries.
  std::vector<unsigned> freed_ids;
};

/// Transport block bits carried by a code block.
struct cb_slice {
  unsigned offset;
  unsigned length;
};

class PuschDecoderHwBackendFixture : public ::testing::TestWithParam<bool>
{
protected:
  void SetUp() override
  {
    // Random transport block followed by its CRC24A, as the code block messages carry it.
    std::mt19937 rgen(4321);
    transport_block.resize(tbs_bytes);
    std::generate(transport_block.begin(), transport_block.end(), [&rgen]() { return rgen() & 0xff; });

    std::shared_ptr<crc_calculator_factory> crc_factory = create_crc_calculator_factory_sw("auto");
    ASSERT_NE(crc_factory, nullptr);
    crc_calculator_checksum_t crc = crc_factory->create(crc_generator_poly::CRC24A)->calculate_byte(transport_block);
    reference.resize(tbs_bytes * 8 + 24);
    ocuduvec::copy(reference.get_buffer().first(tbs_bytes), transport_block);
    for (unsigned i_byte = 0; i_byte != 3; ++i_byte) {
      reference.insert((crc >> (16 - 8 * i_byte)) & 0xff, tbs_bytes * 8 + 8 * i_byte, 8);
    }
    ASSERT_EQ(crc_factory->create(crc_generator_poly::CRC24A)->calculate(reference), 0);

    backend = std::make_shared<fake_backend>();

    pusch_decoder_factory_hw_configuration config;
    config.segmenter_factory  = create_ldpc_segmenter_rx_factory_sw();
    config.crc_factory        = crc_factory;
    config.hw_decoder_backend = backend;
    config.executor           = GetParam() ? &executor : nullptr;
    factory                   = create_pusch_decoder_factory_hw(config);
    ASSERT_NE(factory, nullptr);
    decoder = factory->create();
    ASSERT_NE(decoder, nullptr);

    rx_pool = create_rx_buffer_pool({.max_codeblock_size   = ldpc::MAX_CODEBLOCK_SIZE,
                                     .nof_buffers          = 2,
                                     .nof_codeblocks       = 8,
                                     .expire_timeout_slots = 10,
                                     .external_soft_bits   = true});
    ASSERT_NE(rx_pool, nullptr);
  }

  /// Feeds a transport block worth of soft bits to the decoder.
  void start_decoding(bool new_data, unsigned rv)
  {
    unique_rx_buffer buffer = rx_pool->get_pool().reserve({}, trx_buffer_identifier(to_rnti(0x4601), 0), 2, new_data);
    ASSERT_TRUE(buffer.is_valid());

    pusch_decoder::configuration cfg;
    cfg.base_graph      = ldpc_base_graph_type::BG1;
    cfg.mod             = modulation;
    cfg.nof_layers      = 1;
    cfg.new_data        = new_data;
    cfg.rv              = rv;
    cfg.last_repetition = true;

    pusch_decoder_buffer& decoder_buffer = decoder->new_data(data, std::move(buffer), spy, cfg);

    std::vector<log_likelihood_ratio> llrs(nof_ch_symbols * get_bits_per_symbol(modulation), 1);
    decoder_buffer.on_new_softbits(llrs);
    decoder_buffer.on_end_softbits();
  }

  /// Records the transport block slice of each submitted code block, assuming the requests follow the code block order.
  void record_slices()
  {
    unsigned offset = 0;
    for (const hal::hw_pusch_decoder_cb_request& request : backend->requests) {
      slices[request.config.absolute_cb_id] = {offset, request.config.nof_segment_bits};
      offset += request.config.nof_segment_bits;
    }
    ASSERT_EQ(offset, reference.size());
  }

  /// Completes the request at position \c index with its expected message.
  void complete(unsigned index, bool crc_pass)
  {
    hal::hw_pusch_decoder_cb_request& request = backend->requests[index];
    const cb_slice&                   slice   = slices.at(request.config.absolute_cb_id);
    bit_buffer                        message = bit_buffer::from_bytes(request.message);
    ocuduvec::copy_offset(message, 0, reference, slice.offset, slice.length);
    request.on_complete({.CRC_pass = crc_pass, .nof_ldpc_iterations = nof_iterations});
  }

  /// Runs the transport block completion when the decoder has an executor.
  void run_completion()
  {
    if (GetParam()) {
      ASSERT_TRUE(spy.get_entries().empty());
      ASSERT_TRUE(executor.try_run_next());
    }
    ASSERT_EQ(spy.get_entries().size(), 1);
  }

  std::vector<uint8_t>                       transport_block;
  dynamic_bit_buffer                         reference;
  std::shared_ptr<fake_backend>              backend;
  manual_task_worker_always_enqueue_tasks    executor{16};
  std::shared_ptr<pusch_decoder_factory>     factory;
  std::unique_ptr<pusch_decoder>             decoder;
  std::unique_ptr<rx_buffer_pool_controller> rx_pool;
  std::map<unsigned, cb_slice>               slices;
  std::vector<uint8_t>                       data = std::vector<uint8_t>(tbs_bytes);
  pusch_decoder_notifier_spy                 spy;
};

} // namespace

// The transport block completes once, after the last code block, whatever the completion order.
TEST_P(PuschDecoderHwBackendFixture, CompletionInAnyOrder)
{
  for (bool reverse : {false, true}) {
    spy.clear();
    backend->requests.clear();
    backend->freed_ids.clear();
    start_decoding(true, 0);

    ASSERT_EQ(backend->requests.size(), 2);
    record_slices();

    complete(reverse ? 1 : 0, true);
    ASSERT_TRUE(spy.get_entries().empty());
    ASSERT_FALSE(executor.has_pending_tasks());
    complete(reverse ? 0 : 1, true);
    run_completion();

    const pusch_decoder_result& result = spy.get_entries().front();
    EXPECT_TRUE(result.tb_crc_ok);
    EXPECT_EQ(result.nof_codeblocks_total, 2);
    EXPECT_EQ(result.ldpc_decoder_stats.get_nof_observations(), 2);
    EXPECT_EQ(data, transport_block);
    EXPECT_EQ(backend->freed_ids.size(), 2);
  }
}

// A retransmission only submits the code blocks that failed.
TEST_P(PuschDecoderHwBackendFixture, RetransmissionSubmitsFailedCodeblocks)
{
  start_decoding(true, 0);
  ASSERT_EQ(backend->requests.size(), 2);
  record_slices();
  complete(0, true);
  complete(1, false);
  run_completion();
  EXPECT_FALSE(spy.get_entries().front().tb_crc_ok);
  EXPECT_TRUE(backend->freed_ids.empty());

  spy.clear();
  unsigned failed_cb_id = backend->requests[1].config.absolute_cb_id;
  backend->requests.clear();
  start_decoding(false, 2);
  ASSERT_EQ(backend->requests.size(), 1);
  ASSERT_EQ(backend->requests[0].config.absolute_cb_id, failed_cb_id);
  complete(0, true);
  run_completion();

  const pusch_decoder_result& result = spy.get_entries().front();
  EXPECT_TRUE(result.tb_crc_ok);
  EXPECT_EQ(result.ldpc_decoder_stats.get_nof_observations(), 1);
  EXPECT_EQ(data, transport_block);
}

// Rejected code blocks count as failed and the transport block completes once, in the submitting thread.
TEST_P(PuschDecoderHwBackendFixture, RejectedSubmission)
{
  backend->reject = true;
  start_decoding(true, 0);

  EXPECT_TRUE(backend->requests.empty());
  EXPECT_FALSE(executor.has_pending_tasks());
  ASSERT_EQ(spy.get_entries().size(), 1);
  EXPECT_FALSE(spy.get_entries().front().tb_crc_ok);
  EXPECT_EQ(spy.get_entries().front().nof_codeblocks_total, 2);
}

INSTANTIATE_TEST_SUITE_P(PuschDecoderHwBackend, PuschDecoderHwBackendFixture, ::testing::Bool());
