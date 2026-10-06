// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "crc.h"
#include "transport_block_encode.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include <cuda_runtime.h>
#include <gtest/gtest.h>
#include <numeric>
#include <random>
#include <vector>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Returns true if a CUDA device is available to run the test.
bool has_cuda_device()
{
  int nof_devices = 0;
  return (::cudaGetDeviceCount(&nof_devices) == cudaSuccess) && (nof_devices > 0);
}

/// Payload of pseudo-random bytes, the same for a given size on every run.
std::vector<uint8_t> make_payload(std::size_t nof_bytes)
{
  std::vector<uint8_t>                    data(nof_bytes);
  std::mt19937                            rgen(0x5eed);
  std::uniform_int_distribution<unsigned> dist(0, 255);
  for (uint8_t& byte : data) {
    byte = static_cast<uint8_t>(dist(rgen));
  }
  return data;
}

class pdsch_kernels_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    if (!has_cuda_device()) {
      GTEST_SKIP() << "No CUDA device available";
    }

    // The tables the CRC kernels index are populated once per process.
    ASSERT_TRUE(crc_init_tables());

    cuda_expected<cuda_stream> created = cuda_stream::create();
    ASSERT_TRUE(created.has_value());
    stream = std::move(created.value());

    crc_factory = create_crc_calculator_factory_sw("auto");
    ASSERT_NE(crc_factory, nullptr);
  }

  /// Computes a checksum on the device for a payload held on the host.
  uint32_t compute_on_device(span<const uint8_t> data, crc_generator_poly poly)
  {
    cuda_expected<device_vector<uint8_t>> d_data = device_vector<uint8_t>::create(data.size());
    EXPECT_TRUE(d_data.has_value());
    EXPECT_TRUE(copy_to_device(d_data.value(), span<const uint8_t>(data.data(), data.size())).has_value());

    cuda_expected<device_vector<uint32_t>> d_crc = device_vector<uint32_t>::create(1);
    EXPECT_TRUE(d_crc.has_value());

    int              nof_bits = static_cast<int>(data.size() * 8);
    nr_ldpc_status_t status   = NR_LDPC_SUCCESS;
    switch (poly) {
      case crc_generator_poly::CRC24A:
        status = crc24a_compute(d_data.value().data(), nof_bits, d_crc.value().data(), nullptr);
        break;
      case crc_generator_poly::CRC24B:
        status = crc24b_compute(d_data.value().data(), nof_bits, d_crc.value().data(), nullptr);
        break;
      case crc_generator_poly::CRC16:
        status =
            crc16_compute(d_data.value().data(), nof_bits, reinterpret_cast<uint16_t*>(d_crc.value().data()), nullptr);
        break;
      default:
        EXPECT_TRUE(false) << "unsupported polynomial";
    }
    EXPECT_EQ(status, NR_LDPC_SUCCESS);
    EXPECT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

    uint32_t checksum = 0;
    EXPECT_TRUE(copy_to_host(span<uint32_t>(&checksum, 1), d_crc.value()).has_value());

    unsigned nof_crc_bits = get_crc_size(poly);
    return checksum & ((nof_crc_bits >= 32) ? ~0U : ((1U << nof_crc_bits) - 1U));
  }

  cuda_stream                             stream;
  std::shared_ptr<crc_calculator_factory> crc_factory;
};

} // namespace

TEST_F(pdsch_kernels_test, crc24a_matches_the_generic_calculator)
{
  std::unique_ptr<crc_calculator> reference = crc_factory->create(crc_generator_poly::CRC24A);
  ASSERT_NE(reference, nullptr);

  // A transport block is a few kilobytes; the sizes below bracket that range.
  for (std::size_t nof_bytes : {64U, 256U, 1024U, 3072U, 8192U}) {
    std::vector<uint8_t> payload = make_payload(nof_bytes);
    EXPECT_EQ(compute_on_device(payload, crc_generator_poly::CRC24A), reference->calculate_byte(payload))
        << "payload of " << nof_bytes << " bytes";
  }
}

TEST_F(pdsch_kernels_test, crc24b_matches_the_generic_calculator)
{
  std::unique_ptr<crc_calculator> reference = crc_factory->create(crc_generator_poly::CRC24B);
  ASSERT_NE(reference, nullptr);

  for (std::size_t nof_bytes : {64U, 512U, 1024U}) {
    std::vector<uint8_t> payload = make_payload(nof_bytes);
    EXPECT_EQ(compute_on_device(payload, crc_generator_poly::CRC24B), reference->calculate_byte(payload))
        << "payload of " << nof_bytes << " bytes";
  }
}

TEST_F(pdsch_kernels_test, crc16_matches_the_generic_calculator)
{
  std::unique_ptr<crc_calculator> reference = crc_factory->create(crc_generator_poly::CRC16);
  ASSERT_NE(reference, nullptr);

  for (std::size_t nof_bytes : {64U, 512U, 1024U}) {
    std::vector<uint8_t> payload = make_payload(nof_bytes);
    EXPECT_EQ(compute_on_device(payload, crc_generator_poly::CRC16), reference->calculate_byte(payload))
        << "payload of " << nof_bytes << " bytes";
  }
}

TEST_F(pdsch_kernels_test, an_all_zero_payload_gives_a_zero_checksum)
{
  // The checksum of an all-zero message is zero for these polynomials, which catches a table
  // that was never populated: an uninitialised table also returns zero for other payloads.
  std::unique_ptr<crc_calculator> reference = crc_factory->create(crc_generator_poly::CRC24A);
  std::vector<uint8_t>            zeros(1024, 0);

  EXPECT_EQ(compute_on_device(zeros, crc_generator_poly::CRC24A), reference->calculate_byte(zeros));

  // A payload differing in one bit must not give the same checksum.
  std::vector<uint8_t> one_bit = zeros;
  one_bit[512]                 = 0x01;
  EXPECT_NE(compute_on_device(one_bit, crc_generator_poly::CRC24A),
            compute_on_device(zeros, crc_generator_poly::CRC24A));
}

TEST_F(pdsch_kernels_test, the_transport_block_encoder_is_configured_and_reports_its_geometry)
{
  tb_encoder_handle_t encoder = nullptr;
  ASSERT_EQ(tb_encoder_create(&encoder), NR_LDPC_SUCCESS);
  ASSERT_NE(encoder, nullptr);

  // A 273 PRB, 4 layer, 64QAM allocation, which is the shape the downlink runs at full rate.
  tb_encoder_config_t config = {};
  config.tb_size_bits        = 24576;
  config.num_layers          = 4;
  config.modulation_order    = 6;
  config.num_allocated_res   = 49152;
  config.redundancy_version  = 0;
  config.code_rate           = 0.5F;
  config.n_RNTI              = 0x1234;
  config.n_ID                = 1;
  config.q                   = 0;
  config.enable_scrambling   = true;

  ASSERT_EQ(tb_encoder_configure(encoder, &config), NR_LDPC_SUCCESS);

  // The geometry the encoder derives has to agree with the allocation it was given.
  EXPECT_EQ(tb_encoder_get_output_bits(encoder), config.num_allocated_res);
  EXPECT_GT(tb_encoder_get_num_code_blocks(encoder), 0);
  EXPECT_TRUE((tb_encoder_get_base_graph(encoder) == 1) || (tb_encoder_get_base_graph(encoder) == 2));
  EXPECT_GT(tb_encoder_get_lifting_size(encoder), 0);

  tb_encoder_destroy(encoder);
}

TEST_F(pdsch_kernels_test, encoding_the_same_transport_block_twice_gives_the_same_bits)
{
  tb_encoder_handle_t encoder = nullptr;
  ASSERT_EQ(tb_encoder_create(&encoder), NR_LDPC_SUCCESS);

  tb_encoder_config_t config = {};
  config.tb_size_bits        = 8448;
  config.num_layers          = 1;
  config.modulation_order    = 2;
  config.num_allocated_res   = 16896;
  config.redundancy_version  = 0;
  config.code_rate           = 0.5F;
  config.n_RNTI              = 0x4321;
  config.n_ID                = 3;
  config.q                   = 0;
  config.enable_scrambling   = true;
  ASSERT_EQ(tb_encoder_configure(encoder, &config), NR_LDPC_SUCCESS);

  std::vector<uint8_t>                  payload = make_payload(config.tb_size_bits / 8);
  cuda_expected<device_vector<uint8_t>> d_input = device_vector<uint8_t>::create(payload.size());
  ASSERT_TRUE(d_input.has_value());
  ASSERT_TRUE(copy_to_device(d_input.value(), span<const uint8_t>(payload)).has_value());

  const std::size_t                     nof_output_bytes = tb_encoder_get_output_bits(encoder) / 8;
  cuda_expected<device_vector<uint8_t>> d_first          = device_vector<uint8_t>::create(nof_output_bytes);
  cuda_expected<device_vector<uint8_t>> d_second         = device_vector<uint8_t>::create(nof_output_bytes);
  ASSERT_TRUE(d_first.has_value());
  ASSERT_TRUE(d_second.has_value());

  ASSERT_EQ(tb_encoder_encode(encoder, d_input.value().data(), d_first.value().data(), nullptr), NR_LDPC_SUCCESS);
  ASSERT_EQ(tb_encoder_encode(encoder, d_input.value().data(), d_second.value().data(), nullptr), NR_LDPC_SUCCESS);
  ASSERT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

  std::vector<uint8_t> first(nof_output_bytes);
  std::vector<uint8_t> second(nof_output_bytes);
  ASSERT_TRUE(copy_to_host(span<uint8_t>(first), d_first.value()).has_value());
  ASSERT_TRUE(copy_to_host(span<uint8_t>(second), d_second.value()).has_value());

  // The encoder holds state between calls, so a repeated encode is the cheapest check that
  // none of it leaks from one transmission into the next.
  EXPECT_EQ(first, second);

  // An encoder that produced nothing would also pass the comparison above.
  EXPECT_NE(std::accumulate(first.begin(), first.end(), 0U), 0U);

  tb_encoder_destroy(encoder);
}
