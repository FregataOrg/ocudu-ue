// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_processors/pusch/ulsch_demultiplex.h"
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

/// Ratios each resource element of the grant carries.
constexpr unsigned nof_bits_per_re = 2;

/// Resource elements the shared channel occupies.
const std::vector<int> sch_re_indices = {0, 1, 2, 3, 4, 5};

/// Resource elements an acknowledgement took from the shared channel.
const std::vector<int> harq_re_indices = {1, 4};

class ulsch_demultiplex_kernel_test : public ::testing::Test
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

    full_llrs.resize(12);
    for (unsigned i = 0; i != full_llrs.size(); ++i) {
      full_llrs[i] = __float2half(static_cast<float>(i + 1));
    }
  }

  /// Copies a host vector into a device allocation of its own.
  template <typename T>
  cuda::device_vector<T> to_device(const std::vector<T>& source)
  {
    cuda::cuda_expected<cuda::device_vector<T>> allocated = cuda::device_vector<T>::create(source.size());
    EXPECT_TRUE(allocated.has_value());
    if (!allocated.has_value()) {
      return {};
    }

    cuda::cuda_result copied = cuda::copy_to_device(allocated.value(), span<const T>(source.data(), source.size()));
    EXPECT_TRUE(copied.has_value());

    return std::move(allocated.value());
  }

  /// Checks that the gathered ratios carry the grant, with the acknowledgement positions erased.
  void expect_placeholders_erased(const cuda::device_vector<__half>& d_sch_llrs)
  {
    std::vector<__half> demultiplexed_llrs(full_llrs.size());
    cuda::cuda_result   read_back =
        cuda::copy_to_host(span<__half>(demultiplexed_llrs.data(), demultiplexed_llrs.size()), d_sch_llrs);
    ASSERT_TRUE(read_back.has_value()) << read_back.error();

    for (unsigned re = 0; re != sch_re_indices.size(); ++re) {
      bool erased = (sch_re_indices[re] == harq_re_indices[0]) || (sch_re_indices[re] == harq_re_indices[1]);
      for (unsigned bit = 0; bit != nof_bits_per_re; ++bit) {
        unsigned llr_index = re * nof_bits_per_re + bit;
        float    expected  = erased ? 0.0F : static_cast<float>(llr_index + 1);
        EXPECT_FLOAT_EQ(__half2float(demultiplexed_llrs[llr_index]), expected) << "re=" << re << " bit=" << bit;
      }
    }
  }

  cuda::cuda_stream   stream;
  std::vector<__half> full_llrs;
};

} // namespace

TEST_F(ulsch_demultiplex_kernel_test, demultiplexing_the_shared_channel_erases_the_harq_placeholders)
{
  cuda::device_vector<__half> d_full_llrs = to_device(full_llrs);
  cuda::device_vector<int>    d_sch_re    = to_device(sch_re_indices);
  cuda::device_vector<int>    d_harq_re   = to_device(harq_re_indices);

  cuda::cuda_expected<cuda::device_vector<__half>> d_sch_llrs = cuda::device_vector<__half>::create(full_llrs.size());
  ASSERT_TRUE(d_sch_llrs.has_value());

  cuda::ulsch_demultiplex_config config;
  config.d_sch_re_indices         = d_sch_re.data();
  config.nof_sch_re               = static_cast<unsigned>(sch_re_indices.size());
  config.nof_bits_per_re          = nof_bits_per_re;
  config.bits_per_symbol          = nof_bits_per_re;
  config.d_sch_erasure_re_indices = d_harq_re.data();
  config.nof_sch_erasure_re       = static_cast<unsigned>(harq_re_indices.size());

  cuda::cuda_result demultiplexed =
      cuda::demultiplex_sch_llrs(d_sch_llrs.value().data(), d_full_llrs.data(), config, stream);
  ASSERT_TRUE(demultiplexed.has_value()) << demultiplexed.error();

  cuda::cuda_result synchronised = stream.synchronize();
  ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

  expect_placeholders_erased(d_sch_llrs.value());
}

TEST_F(ulsch_demultiplex_kernel_test, the_fused_demultiplex_erases_the_same_placeholders)
{
  cuda::device_vector<__half> d_full_llrs = to_device(full_llrs);
  cuda::device_vector<int>    d_sch_re    = to_device(sch_re_indices);
  cuda::device_vector<int>    d_harq_re   = to_device(harq_re_indices);

  cuda::cuda_expected<cuda::device_vector<__half>> d_sch_llrs = cuda::device_vector<__half>::create(full_llrs.size());
  cuda::cuda_expected<cuda::device_vector<cuda::uci_decode_result>> d_harq_result =
      cuda::device_vector<cuda::uci_decode_result>::create(1);
  ASSERT_TRUE(d_sch_llrs.has_value());
  ASSERT_TRUE(d_harq_result.has_value());

  cuda::ulsch_demultiplex_config config;
  config.d_sch_re_indices         = d_sch_re.data();
  config.nof_sch_re               = static_cast<unsigned>(sch_re_indices.size());
  config.nof_bits_per_re          = nof_bits_per_re;
  config.bits_per_symbol          = nof_bits_per_re;
  config.d_sch_erasure_re_indices = d_harq_re.data();
  config.nof_sch_erasure_re       = static_cast<unsigned>(harq_re_indices.size());

  cuda::ulsch_uci_field harq_ack;
  harq_ack.d_re_indices = d_harq_re.data();
  harq_ack.nof_re       = static_cast<unsigned>(harq_re_indices.size());
  harq_ack.nof_bits     = 1;
  harq_ack.d_result     = d_harq_result.value().data();

  // The fused entry point gathers the shared channel and decodes the control payload in one
  // launch. The gathered output matches the separate gathering above.
  cuda::cuda_result demultiplexed = cuda::demultiplex_and_detect_uci(
      d_sch_llrs.value().data(), d_full_llrs.data(), config, harq_ack, cuda::ulsch_uci_field(), stream);
  ASSERT_TRUE(demultiplexed.has_value()) << demultiplexed.error();

  cuda::cuda_result synchronised = stream.synchronize();
  ASSERT_TRUE(synchronised.has_value()) << synchronised.error();

  expect_placeholders_erased(d_sch_llrs.value());
}
