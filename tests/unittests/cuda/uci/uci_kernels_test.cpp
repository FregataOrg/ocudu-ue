// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "polar.h"
#include "pusch_sch_llr_compactor.h"
#include "ocudu/ocuduvec/bit.h"
#include "ocudu/phy/upper/channel_coding/channel_coding_factories.h"
#include "ocudu/phy/upper/channel_coding/short/short_block_encoder.h"
#include "ocudu/ran/uci/uci_info.h"
#include <cuda_fp16.h>
#include <cuda_runtime.h>
#include <gtest/gtest.h>
#include <memory>
#include <vector>

using namespace ocudu;

namespace {

/// Returns true if a CUDA device is available to run the test.
bool has_cuda_device()
{
  int nof_devices = 0;
  return (::cudaGetDeviceCount(&nof_devices) == cudaSuccess) && (nof_devices > 0);
}

/// Owns a device allocation for the duration of a test case.
template <typename T>
class device_buffer
{
public:
  explicit device_buffer(std::size_t nof_elements)
  {
    if (::cudaMalloc(&ptr, nof_elements * sizeof(T)) != cudaSuccess) {
      ptr = nullptr;
    }
  }
  ~device_buffer() { ::cudaFree(ptr); }

  device_buffer(const device_buffer&)            = delete;
  device_buffer& operator=(const device_buffer&) = delete;

  T* data() { return ptr; }

private:
  T* ptr = nullptr;
};

class uci_kernels_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    if (!has_cuda_device()) {
      GTEST_SKIP() << "No CUDA device available";
    }
  }
};

} // namespace

TEST_F(uci_kernels_test, the_polar_encoder_matches_the_generic_chain)
{
  // The generic chain the device output is compared against.
  std::shared_ptr<polar_factory> factory = create_polar_factory_sw();
  ASSERT_NE(factory, nullptr);

  std::unique_ptr<polar_code>         code         = factory->create_code();
  std::unique_ptr<polar_allocator>    allocator    = factory->create_allocator();
  std::unique_ptr<polar_encoder>      encoder      = factory->create_encoder();
  std::unique_ptr<polar_rate_matcher> rate_matcher = factory->create_rate_matcher();
  ASSERT_NE(code, nullptr);
  ASSERT_NE(allocator, nullptr);
  ASSERT_NE(encoder, nullptr);
  ASSERT_NE(rate_matcher, nullptr);

  polar_handle_t handle = nullptr;
  ASSERT_EQ(polar_create(&handle), NR_LDPC_SUCCESS);
  ASSERT_NE(handle, nullptr);

  // Message and codeword sizes taken from the uplink control channel, where the payload is a
  // few tens of bits and the codeword is shortened, repeated or punctured to fit the grant.
  // Both settings of the channel interleaver are covered, because it is applied after rate
  // matching and a device output that skipped it would still match for the other setting.
  struct test_config {
    unsigned        K;
    unsigned        E;
    polar_code_ibil ibil;
  };
  const std::vector<test_config> configs = {{32, 64, polar_code_ibil::not_present},
                                            {32, 128, polar_code_ibil::present},
                                            {48, 108, polar_code_ibil::not_present},
                                            {56, 864, polar_code_ibil::present},
                                            {64, 256, polar_code_ibil::not_present}};

  // The uplink control channel uses nMax = 10, per TS 38.212 section 6.3.
  static constexpr uint8_t nof_max_code_size_log = 10;

  for (const test_config& config : configs) {
    code->set(config.K, config.E, nof_max_code_size_log, config.ibil);

    // A message that is neither all zeros nor a constant pattern, so that a device output which
    // ignored the input would not match by chance.
    std::vector<uint8_t> message(config.K);
    for (unsigned i = 0; i != config.K; ++i) {
      message[i] = static_cast<uint8_t>((i * 7 + 3) & 1U);
    }

    std::vector<uint8_t> allocated(code->get_N());
    allocator->allocate(allocated, message, *code);

    std::vector<uint8_t> encoded(code->get_N());
    encoder->encode(encoded, allocated, code->get_n());

    std::vector<uint8_t> expected(config.E);
    rate_matcher->rate_match(expected, encoded, *code);

    // The same message through the device, which fuses encoding and rate matching.
    polar_ibil_t device_ibil = (config.ibil == polar_code_ibil::present) ? POLAR_IBIL_PRESENT : POLAR_IBIL_NOT_PRESENT;

    polar_code_config_t device_config = {};
    ASSERT_EQ(polar_code_configure(&device_config, config.K, config.E, nof_max_code_size_log, device_ibil),
              NR_LDPC_SUCCESS)
        << "K=" << config.K << " E=" << config.E;
    ASSERT_EQ(polar_configure(handle, &device_config), NR_LDPC_SUCCESS) << "K=" << config.K << " E=" << config.E;

    // The device fuses encoding and rate matching, and takes the allocated vector rather than
    // the message, so the allocation stage above is shared by both sides of the comparison.
    device_buffer<uint8_t> d_input(allocated.size());
    device_buffer<uint8_t> d_output(config.E);
    ASSERT_NE(d_input.data(), nullptr);
    ASSERT_NE(d_output.data(), nullptr);
    ASSERT_EQ(::cudaMemcpy(d_input.data(), allocated.data(), allocated.size(), cudaMemcpyHostToDevice), cudaSuccess);

    ASSERT_EQ(polar_encode_rate_match_u8(handle, d_output.data(), d_input.data(), nullptr), NR_LDPC_SUCCESS)
        << "K=" << config.K << " E=" << config.E;
    ASSERT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

    std::vector<uint8_t> actual(config.E);
    ASSERT_EQ(::cudaMemcpy(actual.data(), d_output.data(), config.E, cudaMemcpyDeviceToHost), cudaSuccess);

    EXPECT_EQ(expected, actual) << "K=" << config.K << " E=" << config.E;
  }

  polar_destroy(handle);
}

TEST_F(uci_kernels_test, the_short_block_decoder_matches_the_generic_encoder)
{
  std::unique_ptr<short_block_encoder> encoder = create_short_block_encoder();
  ASSERT_NE(encoder, nullptr);

  static constexpr modulation_scheme modulation      = modulation_scheme::QPSK;
  static constexpr float             llr_magnitude   = 16.0F;
  static constexpr unsigned          bits_per_symbol = 2;

  // Payloads of 1 to 11 bits are the short block range of TS 38.212 section 5.3.3. Every message
  // of every length is covered, which is 4,094 of them in total.
  for (unsigned nof_payload_bits = 1; nof_payload_bits <= 11; ++nof_payload_bits) {
    unsigned nof_encoded_bits = calculate_uci_min_encoded_bits(nof_payload_bits);

    device_buffer<__half>                        d_llrs(nof_encoded_bits);
    device_buffer<pusch_uci_short_decode_result> d_result(1);
    ASSERT_NE(d_llrs.data(), nullptr);
    ASSERT_NE(d_result.data(), nullptr);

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

      ASSERT_EQ(::cudaMemcpy(d_llrs.data(), llrs.data(), llrs.size() * sizeof(__half), cudaMemcpyHostToDevice),
                cudaSuccess);

      pusch_decode_uci_short_block_half(
          d_llrs.data(), nof_encoded_bits, nof_payload_bits, bits_per_symbol, d_result.data(), nullptr);
      ASSERT_EQ(::cudaGetLastError(), cudaSuccess);

      pusch_uci_short_decode_result result = {};
      ASSERT_EQ(::cudaMemcpy(&result, d_result.data(), sizeof(result), cudaMemcpyDeviceToHost), cudaSuccess);
      ASSERT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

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

TEST_F(uci_kernels_test, compacting_the_shared_channel_erases_the_harq_placeholders)
{
  static constexpr unsigned nof_bits_per_re = 2;

  std::vector<__half> full_llrs(12);
  for (unsigned i = 0; i != full_llrs.size(); ++i) {
    full_llrs[i] = __float2half(static_cast<float>(i + 1));
  }

  // The resource elements carrying the shared channel, and those of them which carry a HARQ
  // acknowledgement placeholder and must be erased rather than decoded as data.
  const std::vector<int> sch_re_indices   = {0, 1, 2, 3, 4, 5};
  const std::vector<int> erase_re_indices = {1, 4};

  device_buffer<__half> d_full_llrs(full_llrs.size());
  device_buffer<__half> d_sch_llrs(full_llrs.size());
  device_buffer<int>    d_sch_re(sch_re_indices.size());
  device_buffer<int>    d_erase_re(erase_re_indices.size());
  ASSERT_NE(d_full_llrs.data(), nullptr);
  ASSERT_NE(d_sch_llrs.data(), nullptr);
  ASSERT_NE(d_sch_re.data(), nullptr);
  ASSERT_NE(d_erase_re.data(), nullptr);

  ASSERT_EQ(
      ::cudaMemcpy(d_full_llrs.data(), full_llrs.data(), full_llrs.size() * sizeof(__half), cudaMemcpyHostToDevice),
      cudaSuccess);
  ASSERT_EQ(
      ::cudaMemcpy(d_sch_re.data(), sch_re_indices.data(), sch_re_indices.size() * sizeof(int), cudaMemcpyHostToDevice),
      cudaSuccess);
  ASSERT_EQ(
      ::cudaMemcpy(
          d_erase_re.data(), erase_re_indices.data(), erase_re_indices.size() * sizeof(int), cudaMemcpyHostToDevice),
      cudaSuccess);

  pusch_compact_sch_llrs_half(d_full_llrs.data(),
                              d_sch_llrs.data(),
                              d_sch_re.data(),
                              static_cast<unsigned>(sch_re_indices.size()),
                              nof_bits_per_re,
                              nullptr,
                              d_erase_re.data(),
                              static_cast<unsigned>(erase_re_indices.size()));
  ASSERT_EQ(::cudaGetLastError(), cudaSuccess);
  ASSERT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

  std::vector<__half> compacted_llrs(full_llrs.size());
  ASSERT_EQ(
      ::cudaMemcpy(
          compacted_llrs.data(), d_sch_llrs.data(), compacted_llrs.size() * sizeof(__half), cudaMemcpyDeviceToHost),
      cudaSuccess);

  for (unsigned re = 0; re != sch_re_indices.size(); ++re) {
    bool erased = (sch_re_indices[re] == 1) || (sch_re_indices[re] == 4);
    for (unsigned bit = 0; bit != nof_bits_per_re; ++bit) {
      unsigned llr_index = re * nof_bits_per_re + bit;
      float    expected  = erased ? 0.0F : static_cast<float>(llr_index + 1);
      EXPECT_FLOAT_EQ(__half2float(compacted_llrs[llr_index]), expected) << "re=" << re << " bit=" << bit;
    }
  }
}

TEST_F(uci_kernels_test, the_fused_compaction_erases_the_same_placeholders)
{
  static constexpr unsigned nof_bits_per_re = 2;

  std::vector<__half> full_llrs(12);
  for (unsigned i = 0; i != full_llrs.size(); ++i) {
    full_llrs[i] = __float2half(static_cast<float>(i + 1));
  }

  const std::vector<int> sch_re_indices  = {0, 1, 2, 3, 4, 5};
  const std::vector<int> harq_re_indices = {1, 4};

  device_buffer<__half>                        d_full_llrs(full_llrs.size());
  device_buffer<__half>                        d_sch_llrs(full_llrs.size());
  device_buffer<int>                           d_sch_re(sch_re_indices.size());
  device_buffer<int>                           d_harq_re(harq_re_indices.size());
  device_buffer<pusch_uci_short_decode_result> d_harq_result(1);
  ASSERT_NE(d_full_llrs.data(), nullptr);
  ASSERT_NE(d_sch_llrs.data(), nullptr);
  ASSERT_NE(d_sch_re.data(), nullptr);
  ASSERT_NE(d_harq_re.data(), nullptr);
  ASSERT_NE(d_harq_result.data(), nullptr);

  ASSERT_EQ(
      ::cudaMemcpy(d_full_llrs.data(), full_llrs.data(), full_llrs.size() * sizeof(__half), cudaMemcpyHostToDevice),
      cudaSuccess);
  ASSERT_EQ(
      ::cudaMemcpy(d_sch_re.data(), sch_re_indices.data(), sch_re_indices.size() * sizeof(int), cudaMemcpyHostToDevice),
      cudaSuccess);
  ASSERT_EQ(::cudaMemcpy(
                d_harq_re.data(), harq_re_indices.data(), harq_re_indices.size() * sizeof(int), cudaMemcpyHostToDevice),
            cudaSuccess);

  // The fused entry point compacts the shared channel and decodes the control payload in one
  // launch. The compacted output must match the separate compaction above.
  pusch_compact_sch_and_decode_uci_short_blocks_half(d_full_llrs.data(),
                                                     d_sch_llrs.data(),
                                                     d_sch_re.data(),
                                                     static_cast<unsigned>(sch_re_indices.size()),
                                                     d_harq_re.data(),
                                                     static_cast<unsigned>(harq_re_indices.size()),
                                                     1,
                                                     d_harq_result.data(),
                                                     nullptr,
                                                     0,
                                                     0,
                                                     nullptr,
                                                     nof_bits_per_re,
                                                     nof_bits_per_re,
                                                     nullptr,
                                                     d_harq_re.data(),
                                                     static_cast<unsigned>(harq_re_indices.size()));
  ASSERT_EQ(::cudaGetLastError(), cudaSuccess);
  ASSERT_EQ(::cudaDeviceSynchronize(), cudaSuccess);

  std::vector<__half> compacted_llrs(full_llrs.size());
  ASSERT_EQ(
      ::cudaMemcpy(
          compacted_llrs.data(), d_sch_llrs.data(), compacted_llrs.size() * sizeof(__half), cudaMemcpyDeviceToHost),
      cudaSuccess);

  for (unsigned re = 0; re != sch_re_indices.size(); ++re) {
    bool erased = (sch_re_indices[re] == 1) || (sch_re_indices[re] == 4);
    for (unsigned bit = 0; bit != nof_bits_per_re; ++bit) {
      unsigned llr_index = re * nof_bits_per_re + bit;
      float    expected  = erased ? 0.0F : static_cast<float>(llr_index + 1);
      EXPECT_FLOAT_EQ(__half2float(compacted_llrs[llr_index]), expected) << "re=" << re << " bit=" << bit;
    }
  }
}
