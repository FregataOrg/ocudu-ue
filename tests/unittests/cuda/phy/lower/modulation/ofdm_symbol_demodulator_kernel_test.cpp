// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/managed_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_symbol_demodulator.h"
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

/// Shape of the batch the cases demodulate.
constexpr unsigned dft_size             = 256;
constexpr unsigned nof_subcarriers      = 144;
constexpr unsigned nof_ports            = 2;
constexpr unsigned nof_symbols          = 3;
constexpr unsigned grid_nof_subcarriers = 156;
constexpr unsigned grid_nof_symbols     = 14;
constexpr unsigned grid_nof_ports       = 4;
constexpr unsigned initial_grid_symbol  = 2;
constexpr unsigned window_offset        = 7;

/// Scaling that converts a sample into the units the grid holds.
constexpr float input_scale = 1.0F / 32767.0F;

/// Longest the cases wait for a demodulation.
constexpr std::chrono::microseconds wait_timeout{100000};

/// Builds the transform window of one port and OFDM symbol.
std::vector<ci16_t> make_window(unsigned port, unsigned symbol)
{
  std::vector<ci16_t> window(dft_size);
  for (unsigned sample = 0; sample != dft_size; ++sample) {
    float index    = static_cast<float>(sample);
    float phase    = 0.011F * index * index + 0.3F * static_cast<float>(symbol) + 0.7F * static_cast<float>(port);
    window[sample] = {static_cast<int16_t>(std::lround(12000.0F * std::cos(phase))),
                      static_cast<int16_t>(std::lround(12000.0F * std::sin(phase)))};
  }
  return window;
}

/// Builds the symbol shape the cases demodulate.
cuda::ofdm_symbol_demodulator_config make_config()
{
  cuda::ofdm_symbol_demodulator_config config = {};
  config.dft_size                             = dft_size;
  config.nof_subcarriers                      = nof_subcarriers;
  config.nof_ports                            = nof_ports;
  config.nof_symbols                          = nof_symbols;
  config.grid_nof_subcarriers                 = grid_nof_subcarriers;
  config.grid_nof_symbols                     = grid_nof_symbols;
  config.grid_nof_ports                       = grid_nof_ports;
  config.initial_grid_symbol                  = initial_grid_symbol;
  config.window_offset                        = window_offset;
  config.dft_scale                            = 1.0F / std::sqrt(static_cast<float>(dft_size));
  for (unsigned port = 0; port != nof_ports; ++port) {
    config.grid_ports[port] = port + 1;
  }
  return config;
}

/// \brief Builds the phase compensation coefficient of every OFDM symbol of a batch.
///
/// The coefficients rest on the position of the OFDM symbols within the subframe, so
/// \c first_symbol stands for that position.
std::vector<cf_t> make_phase_compensation(unsigned first_symbol)
{
  std::vector<cf_t> coefficients(nof_symbols);
  for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
    float phase          = 0.17F * static_cast<float>(first_symbol + symbol);
    coefficients[symbol] = {std::cos(phase), std::sin(phase)};
  }
  return coefficients;
}

/// \brief Transforms one window on the host.
///
/// The transform is evaluated term by term, without the scaling a normalized transform applies,
/// which is what the plan on the device produces.
std::vector<cf_t> transform_window(span<const ci16_t> window)
{
  std::vector<cf_t> transformed(dft_size);
  for (unsigned subcarrier = 0; subcarrier != dft_size; ++subcarrier) {
    std::complex<double> accumulated = {};
    for (unsigned sample = 0; sample != dft_size; ++sample) {
      double real = static_cast<double>(window[sample].real()) * input_scale;
      double imag = static_cast<double>(window[sample].imag()) * input_scale;
      double angle =
          -2.0 * M_PI * static_cast<double>(subcarrier) * static_cast<double>(sample) / static_cast<double>(dft_size);
      accumulated += std::complex<double>(real, imag) * std::complex<double>(cos(angle), sin(angle));
    }
    transformed[subcarrier] = {static_cast<float>(accumulated.real()), static_cast<float>(accumulated.imag())};
  }
  return transformed;
}

class ofdm_symbol_demodulator_kernel_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    ASSERT_TRUE(has_cuda_device()) << "No CUDA device available";

    cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
    ASSERT_TRUE(created_stream.has_value());
    stream = std::move(created_stream.value());

    cuda::cuda_expected<cuda::ofdm_symbol_demodulator> created = cuda::ofdm_symbol_demodulator::create();
    ASSERT_TRUE(created.has_value()) << created.error();
    demodulator = std::move(created.value());

    cuda::cuda_expected<cuda::managed_vector<cbf16_t>> created_grid =
        cuda::managed_vector<cbf16_t>::create(grid_nof_ports * grid_nof_symbols * grid_nof_subcarriers);
    ASSERT_TRUE(created_grid.has_value()) << created_grid.error();
    grid = std::move(created_grid.value());
    std::fill(grid.data(), grid.data() + grid.size(), cbf16_t());

    for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
      for (unsigned port = 0; port != nof_ports; ++port) {
        samples.push_back(make_window(port, symbol));
      }
    }
    for (const std::vector<ci16_t>& window : samples) {
      windows.push_back(span<const ci16_t>(window));
    }
  }

  cuda::cuda_stream                stream;
  cuda::ofdm_symbol_demodulator    demodulator;
  cuda::managed_vector<cbf16_t>    grid;
  std::vector<std::vector<ci16_t>> samples;
  std::vector<span<const ci16_t>>  windows;
};

TEST_F(ofdm_symbol_demodulator_kernel_test, demodulates_every_port_and_symbol)
{
  cuda::ofdm_symbol_demodulator_config config = make_config();
  cuda::cuda_result                    result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  ASSERT_TRUE(demodulator.is_valid());

  std::vector<cf_t> phase_compensation = make_phase_compensation(0);
  result =
      demodulator.demodulate(span<cbf16_t>(grid.data(), grid.size()), windows, phase_compensation, input_scale, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = demodulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  unsigned half_grid = nof_subcarriers / 2;
  for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
    for (unsigned port = 0; port != nof_ports; ++port) {
      std::vector<cf_t> transformed = transform_window(windows[symbol * nof_ports + port]);

      for (unsigned subcarrier = 0; subcarrier != nof_subcarriers; ++subcarrier) {
        unsigned source = (subcarrier < half_grid) ? (dft_size - half_grid + subcarrier) : (subcarrier - half_grid);
        double   angle  = 2.0 * M_PI * window_offset * static_cast<double>(source) / static_cast<double>(dft_size);
        cf_t     window_phase(static_cast<float>(cos(angle)), static_cast<float>(sin(angle)));
        cf_t     reference = transformed[source] * phase_compensation[symbol] * config.dft_scale * window_phase;

        unsigned offset =
            (config.grid_ports[port] * grid_nof_symbols + initial_grid_symbol + symbol) * grid_nof_subcarriers +
            subcarrier;
        cf_t produced = to_cf(grid.data()[offset]);

        // A subcarrier is stored as a pair of brain floating point values, which carry 8 bits of
        // mantissa.
        ASSERT_NEAR(produced.real(), reference.real(), 0.05F)
            << "port " << port << " symbol " << symbol << " subcarrier " << subcarrier;
        ASSERT_NEAR(produced.imag(), reference.imag(), 0.05F)
            << "port " << port << " symbol " << symbol << " subcarrier " << subcarrier;
      }
    }
  }
}

TEST_F(ofdm_symbol_demodulator_kernel_test, leaves_the_rest_of_the_grid_alone)
{
  cuda::ofdm_symbol_demodulator_config config = make_config();
  cuda::cuda_result                    result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  std::vector<cf_t> phase_compensation = make_phase_compensation(0);
  result =
      demodulator.demodulate(span<cbf16_t>(grid.data(), grid.size()), windows, phase_compensation, input_scale, stream);
  ASSERT_TRUE(result.has_value()) << result.error();
  result = demodulator.wait(wait_timeout);
  ASSERT_TRUE(result.has_value()) << result.error();

  for (unsigned port = 0; port != grid_nof_ports; ++port) {
    for (unsigned symbol = 0; symbol != grid_nof_symbols; ++symbol) {
      bool demodulated = (port >= 1) && (port <= nof_ports) && (symbol >= initial_grid_symbol) &&
                         (symbol < initial_grid_symbol + nof_symbols);
      for (unsigned subcarrier = 0; subcarrier != grid_nof_subcarriers; ++subcarrier) {
        if (demodulated && (subcarrier < nof_subcarriers)) {
          continue;
        }
        cf_t value = to_cf(grid.data()[(port * grid_nof_symbols + symbol) * grid_nof_subcarriers + subcarrier]);
        ASSERT_EQ(value, cf_t()) << "port " << port << " symbol " << symbol << " subcarrier " << subcarrier;
      }
    }
  }
}

TEST_F(ofdm_symbol_demodulator_kernel_test, applies_the_phase_compensation_of_each_batch)
{
  cuda::ofdm_symbol_demodulator_config config = make_config();
  cuda::cuda_result                    result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  // The OFDM symbols of a subframe share a shape and carry a phase compensation of their own, so
  // the demodulator takes the coefficients of a later batch without being configured again.
  unsigned half_grid = nof_subcarriers / 2;
  for (unsigned first_symbol : {0U, nof_symbols}) {
    std::vector<cf_t> phase_compensation = make_phase_compensation(first_symbol);

    result = demodulator.demodulate(
        span<cbf16_t>(grid.data(), grid.size()), windows, phase_compensation, input_scale, stream);
    ASSERT_TRUE(result.has_value()) << result.error();
    result = demodulator.wait(wait_timeout);
    ASSERT_TRUE(result.has_value()) << result.error();

    for (unsigned symbol = 0; symbol != nof_symbols; ++symbol) {
      for (unsigned port = 0; port != nof_ports; ++port) {
        std::vector<cf_t> transformed = transform_window(windows[symbol * nof_ports + port]);

        for (unsigned subcarrier = 0; subcarrier != nof_subcarriers; ++subcarrier) {
          unsigned source = (subcarrier < half_grid) ? (dft_size - half_grid + subcarrier) : (subcarrier - half_grid);
          double   angle  = 2.0 * M_PI * window_offset * static_cast<double>(source) / static_cast<double>(dft_size);
          cf_t     window_phase(static_cast<float>(cos(angle)), static_cast<float>(sin(angle)));
          cf_t     reference = transformed[source] * phase_compensation[symbol] * config.dft_scale * window_phase;

          unsigned offset =
              (config.grid_ports[port] * grid_nof_symbols + initial_grid_symbol + symbol) * grid_nof_subcarriers +
              subcarrier;
          cf_t produced = to_cf(grid.data()[offset]);

          ASSERT_NEAR(produced.real(), reference.real(), 0.05F) << "first symbol " << first_symbol << " port " << port
                                                                << " symbol " << symbol << " subcarrier " << subcarrier;
          ASSERT_NEAR(produced.imag(), reference.imag(), 0.05F) << "first symbol " << first_symbol << " port " << port
                                                                << " symbol " << symbol << " subcarrier " << subcarrier;
        }
      }
    }
  }
}

TEST_F(ofdm_symbol_demodulator_kernel_test, rejects_a_batch_the_shape_does_not_describe)
{
  span<cbf16_t>     whole_grid(grid.data(), grid.size());
  std::vector<cf_t> phase_compensation = make_phase_compensation(0);

  ASSERT_FALSE(demodulator.demodulate(whole_grid, windows, phase_compensation, input_scale, stream).has_value())
      << "An unconfigured demodulator accepted a batch";

  cuda::ofdm_symbol_demodulator_config config = make_config();
  cuda::cuda_result                    result = demodulator.configure(config, stream);
  ASSERT_TRUE(result.has_value()) << result.error();

  ASSERT_FALSE(demodulator
                   .demodulate(whole_grid,
                               span<const span<const ci16_t>>(windows).first(windows.size() - 1),
                               phase_compensation,
                               input_scale,
                               stream)
                   .has_value())
      << "The demodulator accepted fewer windows than its shape";
  ASSERT_FALSE(
      demodulator.demodulate(whole_grid.first(whole_grid.size() / 2), windows, phase_compensation, input_scale, stream)
          .has_value())
      << "The demodulator accepted a grid smaller than its shape";
  ASSERT_FALSE(
      demodulator
          .demodulate(
              whole_grid, windows, span<const cf_t>(phase_compensation).first(nof_symbols - 1), input_scale, stream)
          .has_value())
      << "The demodulator accepted a phase compensation shorter than its shape";

  std::vector<ci16_t>             short_window(dft_size - 1);
  std::vector<span<const ci16_t>> shortened = windows;
  shortened[0]                              = span<const ci16_t>(short_window);
  ASSERT_FALSE(demodulator.demodulate(whole_grid, shortened, phase_compensation, input_scale, stream).has_value())
      << "The demodulator accepted a window shorter than the transform";
}

TEST_F(ofdm_symbol_demodulator_kernel_test, rejects_a_shape_the_demodulator_cannot_hold)
{
  cuda::ofdm_symbol_demodulator_config config = make_config();
  config.nof_ports                            = cuda::SYMBOL_DEMODULATOR_MAX_PORTS + 1;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted more ports than it holds";

  config             = make_config();
  config.nof_symbols = cuda::SYMBOL_DEMODULATOR_MAX_SYMBOLS + 1;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted more symbols than it holds";

  config                 = make_config();
  config.nof_subcarriers = dft_size + 2;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted more subcarriers than the transform";

  config                     = make_config();
  config.initial_grid_symbol = grid_nof_symbols - 1;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted symbols reaching past the grid";

  config               = make_config();
  config.grid_ports[0] = grid_nof_ports;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted a port reaching past the grid";

  config               = make_config();
  config.window_offset = dft_size;
  ASSERT_FALSE(demodulator.configure(config, stream).has_value())
      << "The demodulator accepted a window offset reaching past the transform";
}

} // namespace
