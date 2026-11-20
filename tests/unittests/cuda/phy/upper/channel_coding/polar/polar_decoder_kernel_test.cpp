// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_decoder.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include <cuda_fp16.h>
#include <cuda_runtime.h>
#include <gtest/gtest.h>
#include <vector>

using namespace ocudu;

namespace {

/// Returns true if a CUDA device is available to run the test.
bool has_cuda_device()
{
  int nof_devices = 0;
  return (::cudaGetDeviceCount(&nof_devices) == cudaSuccess) && (nof_devices > 0);
}

/// Shape a case decodes, and whether the codeword is interleaved after rate matching.
struct decoder_case {
  unsigned        K;
  unsigned        E;
  polar_code_ibil ibil;
};

/// \brief Shapes taken from the uplink control channel.
///
/// Both settings of the channel interleaver are covered, and the codeword is shortened in one case
/// and repeated in another, because rate dematching reverses each of them differently.
const std::vector<decoder_case> cases = {{32, 64, polar_code_ibil::not_present},
                                         {32, 128, polar_code_ibil::present},
                                         {48, 108, polar_code_ibil::not_present},
                                         {64, 256, polar_code_ibil::not_present}};

/// The uplink control channel uses nMax = 10, as per TS 38.212, Section 6.3.
constexpr int nof_max_code_size_log = 10;

/// Magnitude a noiseless channel gives each ratio.
constexpr float llr_magnitude = 16.0F;

class polar_decoder_kernel_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    if (!has_cuda_device()) {
      GTEST_SKIP() << "No CUDA device available";
    }

    cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
    ASSERT_TRUE(created_stream.has_value());
    stream = std::move(created_stream.value());

    cuda::cuda_expected<cuda::polar_decoder> created = cuda::polar_decoder::create();
    ASSERT_TRUE(created.has_value()) << created.error();
    gpu = std::move(created.value());

    factory = create_polar_factory_sw();
    ASSERT_NE(factory, nullptr);
  }

  cuda::cuda_stream              stream;
  cuda::polar_decoder            gpu;
  std::shared_ptr<polar_factory> factory;
};

} // namespace

TEST_F(polar_decoder_kernel_test, the_decoder_recovers_the_message_the_generic_chain_encoded)
{
  std::unique_ptr<polar_code>         code         = factory->create_code();
  std::unique_ptr<polar_allocator>    allocator    = factory->create_allocator();
  std::unique_ptr<polar_encoder>      encoder      = factory->create_encoder();
  std::unique_ptr<polar_rate_matcher> rate_matcher = factory->create_rate_matcher();
  std::unique_ptr<polar_deallocator>  deallocator  = factory->create_deallocator();
  ASSERT_NE(code, nullptr);
  ASSERT_NE(allocator, nullptr);
  ASSERT_NE(encoder, nullptr);
  ASSERT_NE(rate_matcher, nullptr);
  ASSERT_NE(deallocator, nullptr);

  for (const decoder_case& test_case : cases) {
    code->set(test_case.K, test_case.E, nof_max_code_size_log, test_case.ibil);

    // A message that is neither all zeros nor a constant pattern, so that a decoder which ignored
    // the ratios would not match by chance.
    std::vector<uint8_t> message(test_case.K);
    for (unsigned i = 0; i != test_case.K; ++i) {
      message[i] = static_cast<uint8_t>((i * 7 + 3) & 1U);
    }

    std::vector<uint8_t> allocated(code->get_N());
    allocator->allocate(allocated, message, *code);

    std::vector<uint8_t> encoded(code->get_N());
    encoder->encode(encoded, allocated, code->get_n());

    std::vector<uint8_t> codeword(test_case.E);
    rate_matcher->rate_match(codeword, encoded, *code);

    // A noiseless channel, so that any mismatch is the decoder rather than the signal.
    std::vector<__half> llrs(test_case.E);
    for (unsigned i = 0; i != test_case.E; ++i) {
      llrs[i] = __float2half(codeword[i] ? -llr_magnitude : llr_magnitude);
    }

    cuda::polar_ibil device_ibil =
        (test_case.ibil == polar_code_ibil::present) ? cuda::polar_ibil::present : cuda::polar_ibil::not_present;

    cuda::cuda_expected<cuda::polar_code_config> device_code = cuda::build_polar_code(
        static_cast<int>(test_case.K), static_cast<int>(test_case.E), nof_max_code_size_log, device_ibil);
    ASSERT_TRUE(device_code.has_value()) << device_code.error() << ", K=" << test_case.K << " E=" << test_case.E;

    cuda::cuda_result configured = gpu.configure(device_code.value(), stream);
    ASSERT_TRUE(configured.has_value()) << configured.error() << ", K=" << test_case.K << " E=" << test_case.E;

    cuda::cuda_expected<cuda::device_vector<__half>>  d_llrs   = cuda::device_vector<__half>::create(llrs.size());
    cuda::cuda_expected<cuda::device_vector<uint8_t>> d_output = cuda::device_vector<uint8_t>::create(code->get_N());
    ASSERT_TRUE(d_llrs.has_value());
    ASSERT_TRUE(d_output.has_value());

    cuda::cuda_result copied = cuda::copy_to_device(d_llrs.value(), span<const __half>(llrs.data(), llrs.size()));
    ASSERT_TRUE(copied.has_value()) << copied.error();

    // The device fuses rate dematching and decoding, so it takes the ratios of the grant and
    // returns the decoded codeword positions.
    cuda::cuda_result decoded = gpu.decode(d_output.value().data(), d_llrs.value().data(), stream);
    ASSERT_TRUE(decoded.has_value()) << decoded.error() << ", K=" << test_case.K << " E=" << test_case.E;

    cuda::cuda_result synchronised = stream.synchronize();
    ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

    std::vector<uint8_t> decoded_positions(code->get_N());
    cuda::cuda_result    read_back =
        cuda::copy_to_host(span<uint8_t>(decoded_positions.data(), decoded_positions.size()), d_output.value());
    ASSERT_TRUE(read_back.has_value()) << read_back.error();

    // The decoder returns every position of the codeword, and the message sits at the unfrozen
    // ones. The generic deallocator picks them out, which is what the receive chain does next.
    std::vector<uint8_t> recovered(test_case.K);
    deallocator->deallocate(recovered, decoded_positions, *code);

    EXPECT_EQ(message, recovered) << "K=" << test_case.K << " E=" << test_case.E;
  }
}
