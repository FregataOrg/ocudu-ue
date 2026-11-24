// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_coding/short/short_block_detector.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/short/short_block_encoder.h"
#include "ocudu/ran/uci/uci_info.h"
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

class short_block_detector_kernel_test : public ::testing::Test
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
  }

  cuda::cuda_stream stream;
};

} // namespace

TEST_F(short_block_detector_kernel_test, the_detector_matches_the_generic_encoder)
{
  std::unique_ptr<short_block_encoder> encoder = create_short_block_encoder();
  ASSERT_NE(encoder, nullptr);

  constexpr modulation_scheme modulation      = modulation_scheme::QPSK;
  constexpr float             llr_magnitude   = 16.0F;
  constexpr unsigned          bits_per_symbol = 2;

  // Payloads of 1 to 11 bits are the short block range of TS 38.212, Section 5.3.3. Every message
  // of every length is covered.
  for (unsigned nof_payload_bits = 1; nof_payload_bits <= cuda::max_uci_short_bits; ++nof_payload_bits) {
    unsigned nof_encoded_bits = calculate_uci_min_encoded_bits(nof_payload_bits);

    cuda::cuda_expected<cuda::device_vector<__half>> d_llrs = cuda::device_vector<__half>::create(nof_encoded_bits);
    cuda::cuda_expected<cuda::device_vector<cuda::uci_decode_result>> d_result =
        cuda::device_vector<cuda::uci_decode_result>::create(1);
    ASSERT_TRUE(d_llrs.has_value());
    ASSERT_TRUE(d_result.has_value());

    for (unsigned message = 0, message_end = 1U << nof_payload_bits; message != message_end; ++message) {
      static_vector<uint8_t, 32> unpacked_message(nof_payload_bits);
      ocuduvec::bit_unpack(unpacked_message, message, nof_payload_bits);

      static_vector<uint8_t, 32> codeword(nof_encoded_bits);
      encoder->encode(codeword, unpacked_message, modulation);

      // A noiseless channel, so that any mismatch is the decoder rather than the signal.
      std::vector<__half> llrs(nof_encoded_bits);
      for (unsigned i = 0; i != nof_encoded_bits; ++i) {
        llrs[i] = __float2half(codeword[i] ? -llr_magnitude : llr_magnitude);
      }

      cuda::cuda_result copied = cuda::copy_to_device(d_llrs.value(), span<const __half>(llrs.data(), llrs.size()));
      ASSERT_TRUE(copied.has_value()) << copied.error();

      cuda::cuda_result detected = cuda::detect_short_block(
          d_result.value().data(), d_llrs.value().data(), nof_encoded_bits, nof_payload_bits, bits_per_symbol, stream);
      ASSERT_TRUE(detected.has_value()) << detected.error();

      cuda::cuda_result synchronised = stream.synchronize();
      ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

      cuda::uci_decode_result result = {};
      cuda::cuda_result read_back    = cuda::copy_to_host(span<cuda::uci_decode_result>(&result, 1), d_result.value());
      ASSERT_TRUE(read_back.has_value()) << read_back.error();

      ASSERT_EQ(result.decoded, 1) << "payload_bits=" << nof_payload_bits << " message=" << message;
      ASSERT_EQ(result.status, 1) << "payload_bits=" << nof_payload_bits << " message=" << message;
      ASSERT_EQ(result.nof_bits, nof_payload_bits) << "payload_bits=" << nof_payload_bits << " message=" << message;
      for (unsigned i = 0; i != nof_payload_bits; ++i) {
        ASSERT_EQ(result.payload[i], unpacked_message[i])
            << "payload_bits=" << nof_payload_bits << " message=" << message << " bit=" << i;
      }
    }
  }
}

TEST_F(short_block_detector_kernel_test, ratios_that_cancel_each_other_are_not_trusted)
{
  // The grant carries the codeword twice, and the two copies have opposite signs. Every ratio
  // holds energy, so the detector runs, but the dematched codeword is all zeros and explains
  // nothing.
  constexpr unsigned nof_payload_bits = 3;
  constexpr unsigned nof_llrs         = 2 * cuda::max_uci_short_code_bits;
  constexpr unsigned bits_per_symbol  = 2;
  constexpr float    llr_magnitude    = 16.0F;

  std::vector<__half> llrs(nof_llrs);
  for (unsigned i = 0; i != nof_llrs; ++i) {
    llrs[i] = __float2half((i < cuda::max_uci_short_code_bits) ? llr_magnitude : -llr_magnitude);
  }

  cuda::cuda_expected<cuda::device_vector<__half>> d_llrs = cuda::device_vector<__half>::create(nof_llrs);
  cuda::cuda_expected<cuda::device_vector<cuda::uci_decode_result>> d_result =
      cuda::device_vector<cuda::uci_decode_result>::create(1);
  ASSERT_TRUE(d_llrs.has_value());
  ASSERT_TRUE(d_result.has_value());

  cuda::cuda_result copied = cuda::copy_to_device(d_llrs.value(), span<const __half>(llrs.data(), llrs.size()));
  ASSERT_TRUE(copied.has_value()) << copied.error();

  cuda::cuda_result detected = cuda::detect_short_block(
      d_result.value().data(), d_llrs.value().data(), nof_llrs, nof_payload_bits, bits_per_symbol, stream);
  ASSERT_TRUE(detected.has_value()) << detected.error();

  cuda::cuda_result synchronised = stream.synchronize();
  ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

  cuda::uci_decode_result result    = {};
  cuda::cuda_result       read_back = cuda::copy_to_host(span<cuda::uci_decode_result>(&result, 1), d_result.value());
  ASSERT_TRUE(read_back.has_value()) << read_back.error();

  ASSERT_EQ(result.decoded, 1);
  ASSERT_EQ(result.status, 0) << "The detector trusted a codeword that carries no energy";
}

TEST_F(short_block_detector_kernel_test, a_modulation_order_longer_than_a_codeword_is_rejected)
{
  // A payload of 1 bit is repeated over 1 modulation symbol, so the modulation order is the length
  // of the dematched codeword. An order above that length would write past it.
  constexpr unsigned nof_payload_bits = 1;
  constexpr unsigned nof_llrs         = 2 * cuda::max_uci_short_code_bits;
  constexpr unsigned bits_per_symbol  = 2 * cuda::max_uci_short_code_bits;

  cuda::cuda_expected<cuda::device_vector<__half>> d_llrs = cuda::device_vector<__half>::create(nof_llrs);
  cuda::cuda_expected<cuda::device_vector<cuda::uci_decode_result>> d_result =
      cuda::device_vector<cuda::uci_decode_result>::create(1);
  ASSERT_TRUE(d_llrs.has_value());
  ASSERT_TRUE(d_result.has_value());

  cuda::cuda_result detected = cuda::detect_short_block(
      d_result.value().data(), d_llrs.value().data(), nof_llrs, nof_payload_bits, bits_per_symbol, stream);
  ASSERT_FALSE(detected.has_value()) << "The detector took a modulation order it cannot dematch";
}
