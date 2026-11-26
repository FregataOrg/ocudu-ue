// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/managed_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_prach_demodulator.h"
#include <cmath>
#include <complex>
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

/// Shape of the occasion the cases demodulate.
constexpr unsigned dft_size             = 256;
constexpr unsigned sequence_length      = 139;
constexpr unsigned nof_symbols          = 2;
constexpr unsigned nof_fd_occasions     = 3;
constexpr unsigned cyclic_prefix_length = 40;
constexpr unsigned prach_grid_size      = 216;
constexpr unsigned input_nof_samples    = cyclic_prefix_length + nof_symbols * dft_size;
constexpr unsigned symbol_stride        = sequence_length;
constexpr unsigned fd_occasion_stride   = nof_symbols * sequence_length;

/// Longest the cases wait for a demodulation.
constexpr std::chrono::microseconds wait_timeout{100000};

/// Builds the baseband samples of one occasion.
std::vector<cf_t> make_input()
{
  std::vector<cf_t> input(input_nof_samples);
  for (unsigned sample = 0; sample != input_nof_samples; ++sample) {
    float index   = static_cast<float>(sample);
    float phase   = 0.013F * index * index + 0.21F * index;
    input[sample] = {0.4F * std::cos(phase), 0.4F * std::sin(phase)};
  }
  return input;
}

/// Builds the occasion shape the cases demodulate.
cuda::ofdm_prach_demodulator_config make_config()
{
  cuda::ofdm_prach_demodulator_config config = {};
  config.dft_size                            = dft_size;
  config.sequence_length                     = sequence_length;
  config.nof_symbols                         = nof_symbols;
  config.nof_fd_occasions                    = nof_fd_occasions;
  config.input_nof_samples                   = input_nof_samples;
  config.cyclic_prefix_length                = cyclic_prefix_length;
  config.prach_grid_size                     = prach_grid_size;
  config.symbol_stride                       = symbol_stride;
  config.fd_occasion_stride                  = fd_occasion_stride;
  config.dft_scale                           = 1.0F / std::sqrt(static_cast<float>(dft_size));
  for (unsigned occasion = 0; occasion != nof_fd_occasions; ++occasion) {
    config.initial_subcarrier[occasion] = occasion * 25;
  }
  return config;
}

/// \brief Transforms one OFDM symbol of the occasion on the host.
///
/// The transform is evaluated term by term, without the scaling a normalized transform applies,
/// which is what the plan on the device produces.
std::vector<cf_t> transform_symbol(span<const cf_t> input, unsigned symbol)
{
  std::vector<cf_t> transformed(dft_size);
  for (unsigned subcarrier = 0; subcarrier != dft_size; ++subcarrier) {
    std::complex<double> accumulated = {};
    for (unsigned sample = 0; sample != dft_size; ++sample) {
      cf_t   value = input[cyclic_prefix_length + symbol * dft_size + sample];
      double angle =
          -2.0 * M_PI * static_cast<double>(subcarrier) * static_cast<double>(sample) / static_cast<double>(dft_size);
      accumulated += std::complex<double>(value.real(), value.imag()) * std::complex<double>(cos(angle), sin(angle));
    }
    transformed[subcarrier] = {static_cast<float>(accumulated.real()), static_cast<float>(accumulated.imag())};
  }
  return transformed;
}

class ofdm_prach_demodulator_kernel_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_TRUE(has_cuda_device()) << "No CUDA device available";

    cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
    ASSERT_TRUE(created_stream.has_value());
    stream = std::move(created_stream.value());

    cuda::cuda_expected<cuda::ofdm_prach_demodulator> created = cuda::ofdm_prach_demodulator::create();
    ASSERT_TRUE(created.has_value()) << created.error();
    demodulator = std::move(created.value());

    cuda::cuda_expected<cuda::managed_vector<cbf16_t>> created_grid =
        cuda::managed_vector<cbf16_t>::create(nof_fd_occasions * fd_occasion_stride);
    ASSERT_TRUE(created_grid.has_value()) << created_grid.error();
    grid = std::move(created_grid.value());
  }

  /// Compares the PRACH grid against a transform run on the host.
  void verify_grid(span<const cf_t> input, const cuda::ofdm_prach_demodulator_config& config, float tolerance)
  {
    for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
      std::vector<cf_t> transformed = transform_symbol(input, symbol);

      for (unsigned occasion = 0; occasion != nof_fd_occasions; ++occasion) {
        for (unsigned subcarrier = 0; subcarrier != sequence_length; ++subcarrier) {
          unsigned grid_subcarrier = config.initial_subcarrier[occasion] + subcarrier;
          unsigned half_grid       = prach_grid_size / 2;
          unsigned source =
              (grid_subcarrier < half_grid) ? (dft_size - half_grid + grid_subcarrier) : (grid_subcarrier - half_grid);
          cf_t reference = transformed[source] * config.dft_scale;
          cf_t produced  = to_cf(grid.data()[occasion * fd_occasion_stride + symbol * symbol_stride + subcarrier]);

          ASSERT_NEAR(produced.real(), reference.real(), tolerance)
              << "occasion " << occasion << " symbol " << symbol << " subcarrier " << subcarrier;
          ASSERT_NEAR(produced.imag(), reference.imag(), tolerance)
              << "occasion " << occasion << " symbol " << symbol << " subcarrier " << subcarrier;
        }
      }
    }
  }

  cuda::cuda_stream             stream;
  cuda::ofdm_prach_demodulator  demodulator;
  cuda::managed_vector<cbf16_t> grid;
};

TEST_F(ofdm_prach_demodulator_kernel_test, demodulates_every_occasion_and_symbol)
{
  cuda::ofdm_prach_demodulator_config config = make_config();
  cuda::cuda_result                   result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  ASSERT_TRUE(demodulator.is_valid());

  std::vector<cf_t> input = make_input();
  result                  = demodulator.demodulate(span<cbf16_t>(grid.data(), grid.size()), input, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = demodulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  // A subcarrier is stored as a pair of brain floating point values, which carry 8 bits of mantissa.
  verify_grid(input, config, 0.05F);
}

TEST_F(ofdm_prach_demodulator_kernel_test, demodulates_samples_held_as_integers)
{
  constexpr float input_scale = 1.0F / 32767.0F;

  cuda::ofdm_prach_demodulator_config config = make_config();
  cuda::cuda_result                   result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  std::vector<cf_t>   input = make_input();
  std::vector<ci16_t> quantized(input.size());
  std::vector<cf_t>   dequantized(input.size());
  for (unsigned sample = 0; sample != input.size(); ++sample) {
    quantized[sample]   = {static_cast<int16_t>(std::lround(input[sample].real() / input_scale)),
                           static_cast<int16_t>(std::lround(input[sample].imag() / input_scale))};
    dequantized[sample] = {static_cast<float>(quantized[sample].real()) * input_scale,
                           static_cast<float>(quantized[sample].imag()) * input_scale};
  }

  result = demodulator.demodulate(span<cbf16_t>(grid.data(), grid.size()), quantized, input_scale, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = demodulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  verify_grid(dequantized, config, 0.05F);
}

TEST_F(ofdm_prach_demodulator_kernel_test, rejects_an_occasion_the_shape_does_not_describe)
{
  std::vector<cf_t> input = make_input();
  span<cbf16_t>     whole_grid(grid.data(), grid.size());

  ASSERT_FALSE(demodulator.demodulate(whole_grid, input, stream).has_value())
      << "An unconfigured demodulator accepted an occasion";

  cuda::ofdm_prach_demodulator_config config = make_config();
  cuda::cuda_result                   result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  ASSERT_FALSE(demodulator.demodulate(whole_grid.first(whole_grid.size() / 2), input, stream).has_value())
      << "The demodulator accepted a PRACH grid smaller than its shape";
  ASSERT_FALSE(demodulator.demodulate(whole_grid, span<const cf_t>(input).first(input.size() - 1), stream).has_value())
      << "The demodulator accepted an occasion shorter than its shape";
}

TEST_F(ofdm_prach_demodulator_kernel_test, rejects_a_shape_the_demodulator_cannot_hold)
{
  cuda::ofdm_prach_demodulator_config config = make_config();
  config.nof_fd_occasions                    = cuda::PRACH_DEMODULATOR_MAX_FD_OCCASIONS + 1;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted more occasions than it holds";

  config                   = make_config();
  config.input_nof_samples = cyclic_prefix_length;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted an occasion without OFDM symbols";

  config                 = make_config();
  config.prach_grid_size = dft_size + 2;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted a PRACH grid wider than the transform";

  config                                          = make_config();
  config.initial_subcarrier[nof_fd_occasions - 1] = prach_grid_size;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted an occasion reaching past the PRACH grid";
}

} // namespace
