// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Parameters shared by the target-specific kernels of the Highway channel equalizer.
///
/// Each source file channel_equalizer_hwy_<target>.cpp compiles the kernels of channel_equalizer_hwy_kernels.h for one
/// Highway target. The equalizer selects the kernels of the best target that the CPU supports at run time.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#pragma once

#include "ocudu/adt/complex.h"
#include <array>
#include <cstdint>

namespace ocudu {
namespace equalizer_hwy {

/// Maximum number of receive ports.
constexpr unsigned max_nof_ports = 8;

/// Maximum number of transmit layers.
constexpr unsigned max_nof_layers = 8;

/// \brief Arguments of an equalization.
///
/// The equalizer validates the arguments and removes the receive ports with an invalid noise variance before calling
/// the kernels.
struct equalize_args {
  /// Equalized symbols, interleaved by layer.
  cf_t* eq_symbols;
  /// Post-equalization noise variances, interleaved by layer.
  float* eq_noise_vars;
  /// Number of resource elements per layer.
  unsigned nof_re;
  /// Number of receive ports.
  unsigned nof_ports;
  /// Number of transmit layers.
  unsigned nof_layers;
  /// Selects MMSE if true, otherwise ZF.
  bool mmse;
  /// Received symbols of each receive port.
  std::array<const cbf16_t*, max_nof_ports> ch_symbols;
  /// Channel estimates, indexed by receive port and transmit layer.
  std::array<std::array<const cbf16_t*, max_nof_layers>, max_nof_ports> ch_estimates;
  /// Noise variance of each receive port, used by the single-layer kernels.
  std::array<float, max_nof_ports> port_noise_vars;
  /// Noise variance common to all receive ports, used by the multiple-layer kernels.
  float noise_var;
  /// Transmission gain scaling factor.
  float tx_scaling;
};

/// Equalization function of a Highway target.
using equalize_function = void (*)(const equalize_args& args);

/// Entry points of the kernels of a Highway target.
struct target_kernels {
  /// Highway target, or zero if the source file does not compile any.
  int64_t target;
  /// Equalizes a channel of any supported topology.
  equalize_function equalize;
};

/// Gets the kernels for AVX2, from channel_equalizer_hwy_avx2.cpp.
target_kernels get_target_kernels_avx2();

/// Gets the kernels for AVX-512, from channel_equalizer_hwy_avx512.cpp.
target_kernels get_target_kernels_avx512();

/// Gets the kernels for AMD Zen 4, from channel_equalizer_hwy_znver4.cpp.
target_kernels get_target_kernels_znver4();

/// Gets the kernels for Intel Sapphire Rapids, from channel_equalizer_hwy_sapphirerapids.cpp.
target_kernels get_target_kernels_sapphirerapids();

/// \brief Gets the kernels for the native target, the target of the project compiler options.
///
/// They are the kernels of the source file that compiles the native target, or of the best one that the native target
/// supports. They have no target if the native target is older than AVX2.
target_kernels get_target_kernels_native();

/// Gets the kernels for NEON, from channel_equalizer_hwy_neon.cpp.
target_kernels get_target_kernels_neon();

} // namespace equalizer_hwy
} // namespace ocudu
