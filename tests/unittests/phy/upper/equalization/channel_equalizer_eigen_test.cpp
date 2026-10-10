// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Compares the Eigen channel equalizer against the generic one.

#include "ocudu/phy/support/re_buffer.h"
#include "ocudu/phy/upper/equalization/dynamic_ch_est_list.h"
#include "ocudu/phy/upper/equalization/equalization_factories.h"
#include "fmt/format.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

/// Test data corner cases.
enum class corner_case {
  /// Random channel and valid noise variances.
  none,
  /// One layer has a zero channel on a subset of resource elements.
  zero_channel_column,
  /// One receive port has an invalid noise variance.
  invalid_port_noise_var,
  /// All receive ports have zero noise variance.
  zero_noise_var,
};

const char* to_string(corner_case value)
{
  switch (value) {
    case corner_case::none:
      return "none";
    case corner_case::zero_channel_column:
      return "zero_channel_column";
    case corner_case::invalid_port_noise_var:
      return "invalid_port_noise_var";
    case corner_case::zero_noise_var:
      return "zero_noise_var";
  }
  return "";
}

/// Maximum normalized mean square error between the two implementations.
constexpr float max_nmse = 1e-6F;

/// \brief Maximum normalized mean square error for ZF with as many layers as ports.
///
/// The Gram matrix of a square random channel is badly conditioned, and the single precision rounding of each
/// implementation differs by more than \c max_nmse.
constexpr float max_nmse_square_zf = 1e-5F;

/// Channel topology given as number of receive ports and number of transmit layers.
using topology_type = std::pair<unsigned, unsigned>;

/// Topologies supported by both equalizers.
const std::vector<topology_type> topologies = {{1, 1},
                                               {2, 1},
                                               {4, 1},
                                               {8, 1},
                                               {2, 2},
                                               {4, 2},
                                               {4, 3},
                                               {4, 4},
                                               {8, 2},
                                               {8, 3},
                                               {8, 4},
                                               {8, 5},
                                               {8, 6},
                                               {8, 7},
                                               {8, 8}};

/// Test parameters: channel topology, algorithm, number of resource elements, corner case.
using params_type = std::tuple<topology_type, channel_equalizer_algorithm_type, unsigned, corner_case>;

class ChannelEqualizerEigenFixture : public ::testing::TestWithParam<params_type>
{
protected:
  void SetUp() override
  {
    channel_equalizer_algorithm_type algorithm = std::get<1>(GetParam());

    std::shared_ptr<channel_equalizer_factory> eigen_factory = create_channel_equalizer_eigen_factory(algorithm);
    if (!eigen_factory) {
      GTEST_SKIP() << "Built without Eigen.";
    }
    std::shared_ptr<channel_equalizer_factory> generic_factory = create_channel_equalizer_generic_factory(algorithm);
    ASSERT_NE(generic_factory, nullptr);

    eigen_equalizer   = eigen_factory->create();
    generic_equalizer = generic_factory->create();
    ASSERT_NE(eigen_equalizer, nullptr);
    ASSERT_NE(generic_equalizer, nullptr);
  }

  std::unique_ptr<channel_equalizer> eigen_equalizer;
  std::unique_ptr<channel_equalizer> generic_equalizer;
};

TEST_P(ChannelEqualizerEigenFixture, MatchesGeneric)
{
  auto [topology, algorithm, nof_re, corner] = GetParam();
  auto [nof_ports, nof_layers]               = topology;

  ASSERT_TRUE(generic_equalizer->is_supported(nof_ports, nof_layers));
  ASSERT_TRUE(eigen_equalizer->is_supported(nof_ports, nof_layers));

  std::mt19937                          rgen(nof_ports * 1000 + nof_layers * 100 + nof_re);
  std::normal_distribution<float>       normal_dist(0.0F, M_SQRT1_2);
  std::uniform_real_distribution<float> noise_var_dist(0.01F, 0.5F);
  auto                                  complex_normal = [&]() { return cf_t(normal_dist(rgen), normal_dist(rgen)); };

  dynamic_re_buffer<cbf16_t> rx_symbols(nof_ports, nof_re);
  dynamic_ch_est_list        ch_estimates(nof_re, nof_ports, nof_layers);
  for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
    span<cbf16_t> symbols = rx_symbols.get_slice(i_port);
    std::generate(symbols.begin(), symbols.end(), complex_normal);
    for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
      span<cbf16_t> channel = ch_estimates.get_channel(i_port, i_layer);
      std::generate(channel.begin(), channel.end(), complex_normal);
    }
  }

  std::vector<float> noise_var_estimates(nof_ports);
  std::generate(noise_var_estimates.begin(), noise_var_estimates.end(), [&]() { return noise_var_dist(rgen); });

  switch (corner) {
    case corner_case::none:
      break;
    case corner_case::zero_channel_column:
      // Zero the last layer channel on every third resource element.
      for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
        span<cbf16_t> channel = ch_estimates.get_channel(i_port, nof_layers - 1);
        for (unsigned i_re = 0; i_re < nof_re; i_re += 3) {
          channel[i_re] = cf_t();
        }
      }
      break;
    case corner_case::invalid_port_noise_var:
      noise_var_estimates.back() = std::numeric_limits<float>::infinity();
      break;
    case corner_case::zero_noise_var:
      std::fill(noise_var_estimates.begin(), noise_var_estimates.end(), 0.0F);
      break;
  }

  float tx_scaling = 0.7F;

  std::vector<cf_t>  eigen_symbols(nof_re * nof_layers);
  std::vector<float> eigen_noise_vars(nof_re * nof_layers);
  std::vector<cf_t>  generic_symbols(nof_re * nof_layers);
  std::vector<float> generic_noise_vars(nof_re * nof_layers);

  eigen_equalizer->equalize(eigen_symbols, eigen_noise_vars, rx_symbols, ch_estimates, noise_var_estimates, tx_scaling);
  generic_equalizer->equalize(
      generic_symbols, generic_noise_vars, rx_symbols, ch_estimates, noise_var_estimates, tx_scaling);

  double   symbol_error_energy = 0;
  double   symbol_energy       = 0;
  double   nvar_error_energy   = 0;
  double   nvar_energy         = 0;
  unsigned nof_invalid         = 0;
  for (unsigned i = 0, i_end = nof_re * nof_layers; i != i_end; ++i) {
    bool generic_invalid = std::isinf(generic_noise_vars[i]);
    bool eigen_invalid   = std::isinf(eigen_noise_vars[i]);
    ASSERT_EQ(generic_invalid, eigen_invalid) << fmt::format(
        "Validity mismatch at index {}: generic={} eigen={}.", i, generic_noise_vars[i], eigen_noise_vars[i]);
    if (generic_invalid) {
      ASSERT_EQ(eigen_symbols[i], cf_t()) << fmt::format("Invalid symbol {} is not zero.", i);
      ++nof_invalid;
      continue;
    }

    ASSERT_TRUE(std::isfinite(eigen_symbols[i].real()) && std::isfinite(eigen_symbols[i].imag()))
        << fmt::format("Symbol {} is not finite.", i);
    symbol_error_energy += std::norm(std::complex<double>(eigen_symbols[i] - generic_symbols[i]));
    symbol_energy += std::norm(std::complex<double>(generic_symbols[i]));
    nvar_error_energy += std::pow(double(eigen_noise_vars[i]) - double(generic_noise_vars[i]), 2);
    nvar_energy += std::pow(double(generic_noise_vars[i]), 2);
  }

  if (corner == corner_case::zero_channel_column) {
    ASSERT_GT(nof_invalid, 0U) << "The zero channel column did not produce invalid outputs.";
  }
  if (corner == corner_case::zero_noise_var && nof_layers > 1) {
    ASSERT_EQ(nof_invalid, nof_re * nof_layers) << "A zero noise variance must invalidate all outputs.";
  }

  float tolerance = ((algorithm == channel_equalizer_algorithm_type::zf) && (nof_layers == nof_ports))
                        ? max_nmse_square_zf
                        : max_nmse;
  if (symbol_energy > 0) {
    EXPECT_LE(symbol_error_energy / symbol_energy, tolerance) << "Symbol NMSE too large.";
  }
  if (nvar_energy > 0) {
    EXPECT_LE(nvar_error_energy / nvar_energy, tolerance) << "Noise variance NMSE too large.";
  }
}

std::string param_name(const ::testing::TestParamInfo<params_type>& info)
{
  auto [topology, algorithm, nof_re, corner] = info.param;
  auto [nof_ports, nof_layers]               = topology;
  return fmt::format("{}x{}_{}_{}re_{}", nof_layers, nof_ports, to_string(algorithm), nof_re, to_string(corner));
}

INSTANTIATE_TEST_SUITE_P(ChannelEqualizerEigenTest,
                         ChannelEqualizerEigenFixture,
                         ::testing::Combine(::testing::ValuesIn(topologies),
                                            ::testing::Values(channel_equalizer_algorithm_type::zf,
                                                              channel_equalizer_algorithm_type::mmse),
                                            ::testing::Values(1U, 15U, 1237U),
                                            ::testing::Values(corner_case::none,
                                                              corner_case::zero_channel_column,
                                                              corner_case::invalid_port_noise_var,
                                                              corner_case::zero_noise_var)),
                         param_name);

} // namespace
