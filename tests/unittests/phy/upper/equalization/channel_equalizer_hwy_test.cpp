// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Highway channel equalizer unit test.
///
/// The test compares each Highway target against a double precision ZF and MMSE reference, for every supported
/// topology, and against the validity decisions of the generic equalizer where it supports the topology.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#include "ocudu/phy/support/re_buffer.h"
#include "ocudu/phy/upper/equalization/dynamic_ch_est_list.h"
#include "ocudu/phy/upper/equalization/equalization_factories.h"
#include "fmt/format.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

using cd_t = std::complex<double>;

/// Test data corner cases.
enum class corner_case {
  /// Random channel and valid noise variances.
  none,
  /// One layer has a zero channel on a subset of resource elements.
  zero_channel_column,
  /// One receive port has an infinite noise variance.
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

/// Maximum normalized mean square error against the reference.
constexpr double max_nmse = 1e-6;

/// \brief Maximum normalized mean square error for ZF with as many layers as ports.
///
/// The Gram matrix of a square random channel is badly conditioned, which amplifies the single precision rounding.
constexpr double max_nmse_square_zf = 1e-5;

/// Channel topology given as number of receive ports and number of transmit layers.
using topology_type = std::pair<unsigned, unsigned>;

/// Topologies supported by the Highway equalizer.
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

/// Highway architectures. The test skips those that the CPU does not support or the build does not compile.
const std::vector<std::string> architectures = {"auto", "avx2", "avx512", "znver4", "sapphirerapids", "neon"};

/// Test parameters: architecture, channel topology, algorithm, number of resource elements, corner case.
using params_type = std::tuple<std::string, topology_type, channel_equalizer_algorithm_type, unsigned, corner_case>;

/// Equalization result of one resource element and layer, where invalid results have an infinite noise variance.
struct result_type {
  cd_t   symbol;
  double noise_var;
};

/// Inverts a square matrix with Gauss-Jordan elimination and partial pivoting.
std::vector<cd_t> invert(std::vector<cd_t> matrix, unsigned n)
{
  std::vector<cd_t> inverse(n * n);
  for (unsigned i = 0; i != n; ++i) {
    inverse[i * n + i] = 1.0;
  }
  for (unsigned col = 0; col != n; ++col) {
    unsigned pivot = col;
    for (unsigned row = col + 1; row != n; ++row) {
      if (std::abs(matrix[row * n + col]) > std::abs(matrix[pivot * n + col])) {
        pivot = row;
      }
    }
    for (unsigned k = 0; k != n; ++k) {
      std::swap(matrix[col * n + k], matrix[pivot * n + k]);
      std::swap(inverse[col * n + k], inverse[pivot * n + k]);
    }
    cd_t pivot_inv = 1.0 / matrix[col * n + col];
    for (unsigned k = 0; k != n; ++k) {
      matrix[col * n + k] *= pivot_inv;
      inverse[col * n + k] *= pivot_inv;
    }
    for (unsigned row = 0; row != n; ++row) {
      if (row != col) {
        cd_t factor = matrix[row * n + col];
        for (unsigned k = 0; k != n; ++k) {
          matrix[row * n + k] -= factor * matrix[col * n + k];
          inverse[row * n + k] -= factor * inverse[col * n + k];
        }
      }
    }
  }
  return inverse;
}

/// \brief Equalizes in double precision, with the same rules as the equalizers.
///
/// A single layer combines the ports with a valid noise variance and a finite channel. Multiple layers use the largest
/// noise variance, and a zero channel column invalidates the resource element.
std::vector<result_type> reference_equalize(const dynamic_re_buffer<cbf16_t>& rx_symbols,
                                            const dynamic_ch_est_list&        ch_estimates,
                                            const std::vector<float>&         noise_vars,
                                            float                             tx_scaling,
                                            bool                              mmse)
{
  unsigned nof_re     = rx_symbols.get_nof_re();
  unsigned nof_ports  = ch_estimates.get_nof_rx_ports();
  unsigned nof_layers = ch_estimates.get_nof_tx_layers();
  double   inf        = std::numeric_limits<double>::infinity();

  std::vector<result_type> results(nof_re * nof_layers, {0.0, inf});
  auto                     is_valid_noise_var = [](float value) { return (value > 0) && std::isfinite(value); };

  if (nof_layers == 1) {
    for (unsigned i_re = 0; i_re != nof_re; ++i_re) {
      double ch_mod_sq = 0;
      double nvar_acc  = 0;
      cd_t   re_out    = 0;
      for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
        cd_t   h    = to_cf(ch_estimates.get_channel(i_port, 0)[i_re]);
        double norm = std::norm(h);
        if (!is_valid_noise_var(noise_vars[i_port]) || !std::isfinite(norm)) {
          continue;
        }
        ch_mod_sq += norm;
        nvar_acc += norm * noise_vars[i_port];
        re_out += cd_t(to_cf(rx_symbols.get_slice(i_port)[i_re])) * std::conj(h);
      }
      double d_pinv = tx_scaling * ch_mod_sq;
      if ((d_pinv > 0) && std::isfinite(d_pinv)) {
        results[i_re] = {re_out / d_pinv, nvar_acc / (d_pinv * d_pinv)};
      }
    }
    return results;
  }

  double noise_var = *std::max_element(noise_vars.begin(), noise_vars.end());
  if (!std::isnormal(noise_var) || (noise_var < 0)) {
    return results;
  }

  for (unsigned i_re = 0; i_re != nof_re; ++i_re) {
    std::vector<cd_t> H(nof_ports * nof_layers);
    std::vector<cd_t> y(nof_ports);
    bool              zero_column = false;
    for (unsigned i_layer = 0; i_layer != nof_layers; ++i_layer) {
      double column_norm = 0;
      for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
        H[i_port * nof_layers + i_layer] =
            cd_t(to_cf(ch_estimates.get_channel(i_port, i_layer)[i_re])) * double(tx_scaling);
        column_norm += std::norm(H[i_port * nof_layers + i_layer]);
      }
      zero_column |= (column_norm == 0);
    }
    if (zero_column) {
      continue;
    }
    for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
      y[i_port] = to_cf(rx_symbols.get_slice(i_port)[i_re]);
    }

    std::vector<cd_t> G(nof_layers * nof_layers);
    std::vector<cd_t> z(nof_layers);
    for (unsigned i = 0; i != nof_layers; ++i) {
      for (unsigned p = 0; p != nof_ports; ++p) {
        z[i] += std::conj(H[p * nof_layers + i]) * y[p];
        for (unsigned j = 0; j != nof_layers; ++j) {
          G[i * nof_layers + j] += std::conj(H[p * nof_layers + i]) * H[p * nof_layers + j];
        }
      }
      if (mmse) {
        G[i * nof_layers + i] += noise_var;
      }
    }
    std::vector<cd_t> G_inv = invert(G, nof_layers);

    for (unsigned l = 0; l != nof_layers; ++l) {
      cd_t x = 0;
      for (unsigned k = 0; k != nof_layers; ++k) {
        x += G_inv[l * nof_layers + k] * z[k];
      }
      double g_inv_diag = G_inv[l * nof_layers + l].real();
      if (mmse) {
        double gain_rcp                = 1.0 / (1.0 - noise_var * g_inv_diag);
        results[i_re * nof_layers + l] = {x * gain_rcp, gain_rcp - 1.0};
      } else {
        results[i_re * nof_layers + l] = {x, g_inv_diag * noise_var};
      }
    }
  }
  return results;
}

class ChannelEqualizerHwyFixture : public ::testing::TestWithParam<params_type>
{};

TEST_P(ChannelEqualizerHwyFixture, MatchesReference)
{
  auto [arch, topology, algorithm, nof_re, corner] = GetParam();
  auto [nof_ports, nof_layers]                     = topology;

  std::shared_ptr<channel_equalizer_factory> factory = create_channel_equalizer_hwy_factory(algorithm, arch);
  if (!factory) {
    GTEST_SKIP() << fmt::format("The Highway architecture {} is not available.", arch);
  }
  std::unique_ptr<channel_equalizer> equalizer = factory->create();
  ASSERT_NE(equalizer, nullptr);
  ASSERT_TRUE(equalizer->is_supported(nof_ports, nof_layers));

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

  std::vector<float> noise_vars(nof_ports);
  std::generate(noise_vars.begin(), noise_vars.end(), [&]() { return noise_var_dist(rgen); });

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
      noise_vars.back() = std::numeric_limits<float>::infinity();
      break;
    case corner_case::zero_noise_var:
      std::fill(noise_vars.begin(), noise_vars.end(), 0.0F);
      break;
  }

  float tx_scaling = 0.7F;

  std::vector<cf_t>  symbols(nof_re * nof_layers);
  std::vector<float> eq_noise_vars(nof_re * nof_layers);
  equalizer->equalize(symbols, eq_noise_vars, rx_symbols, ch_estimates, noise_vars, tx_scaling);

  std::vector<result_type> expected = reference_equalize(
      rx_symbols, ch_estimates, noise_vars, tx_scaling, algorithm == channel_equalizer_algorithm_type::mmse);

  // The generic equalizer, where it supports the topology, must invalidate the same resource elements.
  std::vector<float>                 generic_noise_vars;
  std::unique_ptr<channel_equalizer> generic = create_channel_equalizer_generic_factory(algorithm)->create();
  if (generic->is_supported(nof_ports, nof_layers)) {
    std::vector<cf_t> generic_symbols(nof_re * nof_layers);
    generic_noise_vars.resize(nof_re * nof_layers);
    generic->equalize(generic_symbols, generic_noise_vars, rx_symbols, ch_estimates, noise_vars, tx_scaling);
  }

  double   symbol_error_energy = 0;
  double   symbol_energy       = 0;
  double   nvar_error_energy   = 0;
  double   nvar_energy         = 0;
  unsigned nof_invalid         = 0;
  for (unsigned i = 0, i_end = nof_re * nof_layers; i != i_end; ++i) {
    bool invalid          = std::isinf(eq_noise_vars[i]);
    bool expected_invalid = std::isinf(expected[i].noise_var);
    ASSERT_EQ(invalid, expected_invalid) << fmt::format(
        "Validity mismatch at index {}: noise variance {}, expected {}.", i, eq_noise_vars[i], expected[i].noise_var);
    if (!generic_noise_vars.empty()) {
      ASSERT_EQ(invalid, std::isinf(generic_noise_vars[i]))
          << fmt::format("Validity mismatch with the generic equalizer at index {}.", i);
    }
    if (invalid) {
      ASSERT_EQ(symbols[i], cf_t()) << fmt::format("Invalid symbol {} is not zero.", i);
      ++nof_invalid;
      continue;
    }

    ASSERT_TRUE(std::isfinite(symbols[i].real()) && std::isfinite(symbols[i].imag()))
        << fmt::format("Symbol {} is not finite.", i);
    symbol_error_energy += std::norm(cd_t(symbols[i]) - expected[i].symbol);
    symbol_energy += std::norm(expected[i].symbol);
    nvar_error_energy += std::pow(double(eq_noise_vars[i]) - expected[i].noise_var, 2);
    nvar_energy += std::pow(expected[i].noise_var, 2);
  }

  if (corner == corner_case::zero_channel_column) {
    ASSERT_GT(nof_invalid, 0U) << "The zero channel column did not produce invalid outputs.";
  }
  if ((corner == corner_case::zero_noise_var) ||
      ((corner == corner_case::invalid_port_noise_var) && (nof_layers > 1))) {
    ASSERT_EQ(nof_invalid, nof_re * nof_layers) << "An invalid noise variance must invalidate all outputs.";
  }

  double tolerance = ((algorithm == channel_equalizer_algorithm_type::zf) && (nof_layers == nof_ports))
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
  auto [arch, topology, algorithm, nof_re, corner] = info.param;
  auto [nof_ports, nof_layers]                     = topology;
  return fmt::format(
      "{}_{}x{}_{}_{}re_{}", arch, nof_layers, nof_ports, to_string(algorithm), nof_re, to_string(corner));
}

INSTANTIATE_TEST_SUITE_P(ChannelEqualizerHwyTest,
                         ChannelEqualizerHwyFixture,
                         ::testing::Combine(::testing::ValuesIn(architectures),
                                            ::testing::ValuesIn(topologies),
                                            ::testing::Values(channel_equalizer_algorithm_type::zf,
                                                              channel_equalizer_algorithm_type::mmse),
                                            ::testing::Values(1U, 15U, 1237U),
                                            ::testing::Values(corner_case::none,
                                                              corner_case::zero_channel_column,
                                                              corner_case::invalid_port_noise_var,
                                                              corner_case::zero_noise_var)),
                         param_name);

} // namespace
