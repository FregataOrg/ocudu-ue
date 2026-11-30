// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_encoder.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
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

/// Shape a case encodes, and whether the codeword is interleaved after rate matching.
struct encoder_case {
  unsigned        K;
  unsigned        E;
  polar_code_ibil ibil;
};

/// \brief Shapes taken from the uplink control channel.
///
/// The payload is a few tens of bits and the codeword is shortened, repeated or punctured to fit
/// the grant. Each of the 3 rate matchings is taken by 1 case: E = 80 punctures, E = 108 shortens
/// and E = 864 repeats. The other 2 cases leave E equal to N. Both settings of the channel
/// interleaver are covered, because it is applied after rate matching and a device output that
/// skipped it would still match for the other setting.
const std::vector<encoder_case> cases = {{32, 64, polar_code_ibil::not_present},
                                         {32, 80, polar_code_ibil::present},
                                         {48, 108, polar_code_ibil::not_present},
                                         {56, 864, polar_code_ibil::present},
                                         {64, 256, polar_code_ibil::not_present}};

/// The uplink control channel uses nMax = 10, as per TS 38.212, Section 6.3.
constexpr int nof_max_code_size_log = 10;

class polar_encoder_kernel_test : public ::testing::Test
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

    cuda::cuda_expected<cuda::polar_encoder> created = cuda::polar_encoder::create();
    ASSERT_TRUE(created.has_value()) << created.error();
    gpu = std::move(created.value());

    factory = create_polar_factory_sw();
    ASSERT_NE(factory, nullptr);
  }

  cuda::cuda_stream              stream;
  cuda::polar_encoder            gpu;
  std::shared_ptr<polar_factory> factory;
};

} // namespace

TEST_F(polar_encoder_kernel_test, the_encoder_matches_the_generic_chain)
{
  std::unique_ptr<polar_code>         code         = factory->create_code();
  std::unique_ptr<polar_allocator>    allocator    = factory->create_allocator();
  std::unique_ptr<polar_encoder>      encoder      = factory->create_encoder();
  std::unique_ptr<polar_rate_matcher> rate_matcher = factory->create_rate_matcher();
  ASSERT_NE(code, nullptr);
  ASSERT_NE(allocator, nullptr);
  ASSERT_NE(encoder, nullptr);
  ASSERT_NE(rate_matcher, nullptr);

  for (const encoder_case& test_case : cases) {
    code->set(test_case.K, test_case.E, nof_max_code_size_log, test_case.ibil);

    // A message that is neither all zeros nor a constant pattern, so that a device output which
    // ignored the input would not match by chance.
    std::vector<uint8_t> message(test_case.K);
    for (unsigned i = 0; i != test_case.K; ++i) {
      message[i] = static_cast<uint8_t>((i * 7 + 3) & 1U);
    }

    std::vector<uint8_t> allocated(code->get_N());
    allocator->allocate(allocated, message, *code);

    std::vector<uint8_t> encoded(code->get_N());
    encoder->encode(encoded, allocated, code->get_n());

    std::vector<uint8_t> expected(test_case.E);
    rate_matcher->rate_match(expected, encoded, *code);

    cuda::polar_ibil device_ibil =
        (test_case.ibil == polar_code_ibil::present) ? cuda::polar_ibil::present : cuda::polar_ibil::not_present;

    cuda::cuda_expected<cuda::polar_code_config> device_code = cuda::build_polar_code(
        static_cast<int>(test_case.K), static_cast<int>(test_case.E), nof_max_code_size_log, device_ibil);
    ASSERT_TRUE(device_code.has_value()) << device_code.error() << ", K=" << test_case.K << " E=" << test_case.E;

    cuda::cuda_result configured = gpu.configure(device_code.value(), stream);
    ASSERT_TRUE(configured.has_value()) << configured.error() << ", K=" << test_case.K << " E=" << test_case.E;

    // The device fuses encoding and rate matching, and takes the allocated vector rather than the
    // message, so the allocation stage above is shared by both sides of the comparison.
    cuda::cuda_expected<cuda::device_vector<uint8_t>> d_input  = cuda::device_vector<uint8_t>::create(allocated.size());
    cuda::cuda_expected<cuda::device_vector<uint8_t>> d_output = cuda::device_vector<uint8_t>::create(test_case.E);
    ASSERT_TRUE(d_input.has_value());
    ASSERT_TRUE(d_output.has_value());

    cuda::cuda_result copied =
        cuda::copy_to_device(d_input.value(), span<const uint8_t>(allocated.data(), allocated.size()));
    ASSERT_TRUE(copied.has_value()) << copied.error();

    cuda::cuda_result encoded_on_device =
        gpu.encode_rate_match(d_output.value().data(), d_input.value().data(), stream);
    ASSERT_TRUE(encoded_on_device.has_value())
        << encoded_on_device.error() << ", K=" << test_case.K << " E=" << test_case.E;

    cuda::cuda_result synchronised = stream.synchronize();
    ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

    std::vector<uint8_t> actual(test_case.E);
    cuda::cuda_result    read_back = cuda::copy_to_host(span<uint8_t>(actual.data(), actual.size()), d_output.value());
    ASSERT_TRUE(read_back.has_value()) << read_back.error();

    EXPECT_EQ(expected, actual) << "K=" << test_case.K << " E=" << test_case.E;
  }
}
