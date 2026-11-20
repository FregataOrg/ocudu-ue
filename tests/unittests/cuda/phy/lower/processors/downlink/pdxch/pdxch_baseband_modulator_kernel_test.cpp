// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/lower/processors/downlink/pdxch/pdxch_baseband_modulator.h"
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

/// Shape of the slot the cases modulate.
constexpr unsigned dft_size             = 256;
constexpr unsigned nof_subcarriers      = 128;
constexpr unsigned nof_ports            = 2;
constexpr unsigned nof_symbols          = 4;
constexpr unsigned cyclic_prefix_length = 18;
constexpr unsigned symbol_size          = dft_size + cyclic_prefix_length;
constexpr unsigned nof_samples          = nof_symbols * symbol_size;

/// Longest the cases wait for a modulation.
constexpr std::chrono::microseconds wait_timeout{100000};

/// Scaling a sample is multiplied by before it is quantized.
constexpr float sample_scale = 32767.0F;

/// \brief Builds a grid whose subcarriers differ between ports and OFDM symbols.
///
/// The phase grows with the square of the subcarrier index, so the transform spreads the energy of
/// the symbol over its samples instead of concentrating it on one.
std::vector<cbf16_t> make_grid()
{
  std::vector<cbf16_t> grid(nof_ports * nof_symbols * nof_subcarriers);
  for (unsigned port = 0, index = 0; port != nof_ports; ++port) {
    for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
      for (unsigned subcarrier = 0; subcarrier != nof_subcarriers; ++subcarrier, ++index) {
        float scaled = static_cast<float>(subcarrier);
        float phase  = 0.05F * scaled * scaled + 0.11F * static_cast<float>(symbol) + 0.59F * static_cast<float>(port);
        grid[index]  = cbf16_t(0.02F * std::cos(phase), 0.02F * std::sin(phase));
      }
    }
  }
  return grid;
}

/// Builds the slot shape the cases modulate, scaled by the factor given.
cuda::pdxch_baseband_modulator_config make_config(float scale)
{
  cuda::pdxch_baseband_modulator_config config = {};
  config.dft_size                              = dft_size;
  config.nof_subcarriers                       = nof_subcarriers;
  config.nof_ports                             = nof_ports;
  config.nof_symbols                           = nof_symbols;
  config.nof_samples                           = nof_samples;
  config.scale                                 = scale;
  for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
    config.cyclic_prefix_lengths[symbol] = cyclic_prefix_length;
    config.symbol_offsets[symbol]        = symbol * symbol_size;
  }
  return config;
}

/// \brief Builds the phase compensation coefficient of every OFDM symbol of a slot.
///
/// The coefficients rest on the position of the slot within the subframe, so \c first_symbol stands
/// for that position.
std::vector<cf_t> make_phase_compensation(unsigned first_symbol)
{
  std::vector<cf_t> coefficients(nof_symbols);
  for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
    float phase          = 0.25F * static_cast<float>(first_symbol + symbol);
    coefficients[symbol] = {std::cos(phase), std::sin(phase)};
  }
  return coefficients;
}

/// \brief Modulates one OFDM symbol of one port on the host.
///
/// The inverse transform is evaluated term by term, without the scaling a normalized transform
/// applies, which is what the plan on the device produces.
std::vector<cf_t> modulate_symbol(span<const cbf16_t> grid, const cuda::pdxch_baseband_modulator_config& config)
{
  std::vector<cf_t> transformed(dft_size);
  unsigned          half_grid = nof_subcarriers / 2;
  for (unsigned sample = 0; sample != dft_size; ++sample) {
    std::complex<double> accumulated = {};
    for (unsigned subcarrier = 0; subcarrier != dft_size; ++subcarrier) {
      int grid_subcarrier = -1;
      if (subcarrier >= dft_size - half_grid) {
        grid_subcarrier = static_cast<int>(subcarrier - (dft_size - half_grid));
      } else if (subcarrier < half_grid) {
        grid_subcarrier = static_cast<int>(subcarrier + half_grid);
      }
      if (grid_subcarrier < 0) {
        continue;
      }
      cf_t   value = to_cf(grid[grid_subcarrier]);
      double angle =
          2.0 * M_PI * static_cast<double>(subcarrier) * static_cast<double>(sample) / static_cast<double>(dft_size);
      accumulated += std::complex<double>(value.real(), value.imag()) * std::complex<double>(cos(angle), sin(angle));
    }
    transformed[sample] = {static_cast<float>(accumulated.real()), static_cast<float>(accumulated.imag())};
  }

  std::vector<cf_t> samples(symbol_size);
  for (unsigned sample = 0; sample != symbol_size; ++sample) {
    unsigned source = (sample < config.cyclic_prefix_lengths[0]) ? (dft_size - config.cyclic_prefix_lengths[0] + sample)
                                                                 : (sample - config.cyclic_prefix_lengths[0]);
    samples[sample] = transformed[source];
  }
  return samples;
}

/// Applies the phase compensation and the scaling one symbol carries.
cf_t rotate_and_scale(cf_t                                         sample,
                      const cuda::pdxch_baseband_modulator_config& config,
                      span<const cf_t>                             phase_compensation,
                      unsigned                                     symbol)
{
  return sample * phase_compensation[symbol] * config.scale;
}

class pdxch_baseband_modulator_kernel_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_TRUE(has_cuda_device()) << "No CUDA device available";

    cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
    ASSERT_TRUE(created_stream.has_value());
    stream = std::move(created_stream.value());

    cuda::cuda_expected<cuda::pdxch_baseband_modulator> created = cuda::pdxch_baseband_modulator::create();
    ASSERT_TRUE(created.has_value()) << created.error();
    modulator = std::move(created.value());

    samples.resize(nof_ports * nof_samples);
  }

  cuda::cuda_stream              stream;
  cuda::pdxch_baseband_modulator modulator;
  std::vector<ci16_t>            samples;
};

TEST_F(pdxch_baseband_modulator_kernel_test, modulates_every_port_and_symbol)
{
  cuda::pdxch_baseband_modulator_config config = make_config(0.4F);
  cuda::cuda_result                     result = modulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  ASSERT_TRUE(modulator.is_valid());

  std::vector<cbf16_t> grid               = make_grid();
  std::vector<cf_t>    phase_compensation = make_phase_compensation(0);
  result                                  = modulator.modulate(samples, grid, phase_compensation, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = modulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  for (unsigned port = 0; port != nof_ports; ++port) {
    for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
      span<const cbf16_t> symbol_grid(grid.data() + (port * nof_symbols + symbol) * nof_subcarriers, nof_subcarriers);
      std::vector<cf_t>   expected = modulate_symbol(symbol_grid, config);

      for (unsigned sample = 0; sample != symbol_size; ++sample) {
        cf_t   reference = rotate_and_scale(expected[sample], config, phase_compensation, symbol);
        ci16_t produced  = samples[port * nof_samples + symbol * symbol_size + sample];
        ASSERT_NEAR(static_cast<float>(produced.real()), reference.real() * sample_scale, 2.0F)
            << "port " << port << " symbol " << symbol << " sample " << sample;
        ASSERT_NEAR(static_cast<float>(produced.imag()), reference.imag() * sample_scale, 2.0F)
            << "port " << port << " symbol " << symbol << " sample " << sample;
      }
    }
  }
}

TEST_F(pdxch_baseband_modulator_kernel_test, saturates_the_samples_above_the_full_scale)
{
  // A scaling the slot cannot hold, so the samples of every symbol reach the full scale.
  cuda::pdxch_baseband_modulator_config config = make_config(100.0F);
  cuda::cuda_result                     result = modulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  std::vector<cbf16_t> grid               = make_grid();
  std::vector<cf_t>    phase_compensation = make_phase_compensation(0);
  result                                  = modulator.modulate(samples, grid, phase_compensation, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = modulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  bool reached_the_full_scale = false;
  for (ci16_t sample : samples) {
    ASSERT_GE(sample.real(), -32768);
    ASSERT_LE(sample.real(), 32767);
    ASSERT_GE(sample.imag(), -32768);
    ASSERT_LE(sample.imag(), 32767);
    reached_the_full_scale = reached_the_full_scale || (sample.real() == 32767) || (sample.real() == -32768) ||
                             (sample.imag() == 32767) || (sample.imag() == -32768);
  }
  ASSERT_TRUE(reached_the_full_scale) << "The slot never reaches the full scale";
}

TEST_F(pdxch_baseband_modulator_kernel_test, modulates_into_a_different_block_each_slot)
{
  cuda::pdxch_baseband_modulator_config config = make_config(0.4F);
  cuda::cuda_result                     result = modulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  std::vector<cbf16_t> grid               = make_grid();
  std::vector<cf_t>    phase_compensation = make_phase_compensation(0);
  result                                  = modulator.modulate(samples, grid, phase_compensation, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = modulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  // The baseband path draws its block from a pool, so a slot rarely lands in the block of the one
  // before it.
  std::vector<ci16_t> other(nof_ports * nof_samples);
  result = modulator.modulate(other, grid, phase_compensation, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = modulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  ASSERT_EQ(samples, other) << "The same grid modulated into two blocks that differ";
}

TEST_F(pdxch_baseband_modulator_kernel_test, applies_the_phase_compensation_of_each_slot)
{
  cuda::pdxch_baseband_modulator_config config = make_config(0.4F);
  cuda::cuda_result                     result = modulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  std::vector<cbf16_t> grid = make_grid();

  // The slots of a subframe share a shape and carry a phase compensation of their own, so the
  // modulator takes the coefficients of the second slot without being configured again.
  for (unsigned first_symbol : {0U, nof_symbols}) {
    std::vector<cf_t> phase_compensation = make_phase_compensation(first_symbol);

    result = modulator.modulate(samples, grid, phase_compensation, stream);
    ASSERT_TRUE(result.has_value()) << result.error();
    result = modulator.wait(wait_timeout);
    ASSERT_TRUE(result.has_value()) << result.error();

    for (unsigned port = 0; port != nof_ports; ++port) {
      for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
        span<const cbf16_t> symbol_grid(grid.data() + (port * nof_symbols + symbol) * nof_subcarriers, nof_subcarriers);
        std::vector<cf_t>   expected = modulate_symbol(symbol_grid, config);

        for (unsigned sample = 0; sample != symbol_size; ++sample) {
          cf_t   reference = rotate_and_scale(expected[sample], config, phase_compensation, symbol);
          ci16_t produced  = samples[port * nof_samples + symbol * symbol_size + sample];
          ASSERT_NEAR(static_cast<float>(produced.real()), reference.real() * sample_scale, 2.0F)
              << "first symbol " << first_symbol << " port " << port << " symbol " << symbol << " sample " << sample;
          ASSERT_NEAR(static_cast<float>(produced.imag()), reference.imag() * sample_scale, 2.0F)
              << "first symbol " << first_symbol << " port " << port << " symbol " << symbol << " sample " << sample;
        }
      }
    }
  }
}

TEST_F(pdxch_baseband_modulator_kernel_test, rejects_a_slot_the_shape_does_not_describe)
{
  std::vector<cbf16_t> grid               = make_grid();
  std::vector<cf_t>    phase_compensation = make_phase_compensation(0);

  ASSERT_FALSE(modulator.modulate(samples, grid, phase_compensation, stream).has_value())
      << "An unconfigured modulator accepted a slot";

  cuda::pdxch_baseband_modulator_config config = make_config(0.4F);
  cuda::cuda_result                     result = modulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  ASSERT_FALSE(modulator.modulate(samples, span<const cbf16_t>(grid).first(grid.size() - 1), phase_compensation, stream)
                   .has_value())
      << "The modulator accepted a grid shorter than its shape";
  ASSERT_FALSE(
      modulator.modulate(span<ci16_t>(samples).first(samples.size() - 1), grid, phase_compensation, stream).has_value())
      << "The modulator accepted a block of samples shorter than its shape";
  ASSERT_FALSE(modulator.modulate(samples, grid, span<const cf_t>(phase_compensation).first(nof_symbols - 1), stream)
                   .has_value())
      << "The modulator accepted a phase compensation shorter than its shape";
}

TEST_F(pdxch_baseband_modulator_kernel_test, rejects_a_shape_the_modulator_cannot_hold)
{
  cuda::pdxch_baseband_modulator_config config = make_config(0.4F);
  config.nof_ports                             = cuda::PDXCH_MODULATOR_MAX_PORTS + 1;
  ASSERT_FALSE(modulator.configure(config, stream).has_value()) << "The modulator accepted more ports than it holds";

  config             = make_config(0.4F);
  config.nof_symbols = cuda::PDXCH_MODULATOR_MAX_SYMBOLS + 1;
  ASSERT_FALSE(modulator.configure(config, stream).has_value()) << "The modulator accepted more symbols than it holds";

  config                 = make_config(0.4F);
  config.nof_subcarriers = dft_size + 2;
  ASSERT_FALSE(modulator.configure(config, stream).has_value())
      << "The modulator accepted more subcarriers than the transform";

  config                   = make_config(0.4F);
  config.symbol_offsets[1] = config.symbol_offsets[0];
  ASSERT_FALSE(modulator.configure(config, stream).has_value()) << "The modulator accepted an empty OFDM symbol";
}

} // namespace
