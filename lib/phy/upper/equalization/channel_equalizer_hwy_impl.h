// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalizer based on Google Highway.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#pragma once

#include "channel_equalizer_hwy_params.h"
#include "ocudu/phy/upper/equalization/channel_equalizer.h"
#include "ocudu/phy/upper/equalization/channel_equalizer_algorithm_type.h"
#include <string>

namespace ocudu {

/// \brief Channel equalizer for the Zero Forcing and the MMSE algorithms based on Google Highway.
///
/// The equalizer validates the inputs and removes the receive ports with an invalid noise variance, and the kernels of
/// a Highway target, selected at construction, compute the equalization:
/// - single layer channels use maximum ratio combining;
/// - two-layer ZF uses the closed-form inverse;
/// - the other multiple layer channels factorize the Gram matrix as \f$L D L^H\f$ and solve by substitution.
class channel_equalizer_hwy_impl : public channel_equalizer
{
public:
  /// Creates the equalizer for the given algorithm, with the kernels of a Highway target.
  channel_equalizer_hwy_impl(channel_equalizer_algorithm_type type_, const equalizer_hwy::target_kernels& kernels_) :
    type(type_), kernels(kernels_)
  {
  }

  // See interface for documentation.
  bool is_supported(unsigned nof_ports, unsigned nof_layers) override;

  // See interface for documentation.
  void equalize(span<cf_t>                       eq_symbols,
                span<float>                      eq_noise_vars,
                const re_buffer_reader<cbf16_t>& ch_symbols,
                const ch_est_list&               ch_estimates,
                span<const float>                noise_var_estimates,
                float                            tx_scaling) override;

private:
  /// Equalization algorithm.
  channel_equalizer_algorithm_type type;
  /// Kernels of the selected Highway target.
  equalizer_hwy::target_kernels kernels;
};

/// \brief Selects the Highway target of an architecture name.
///
/// \param[in] arch Architecture name: \c auto for the best compiled target that the CPU supports, or one of
///                 \c avx2, \c avx512, \c znver4, \c sapphirerapids, \c neon and \c native.
/// \return The kernels of the target, or kernels without target if the name is unknown, the target is not compiled or
///         the CPU does not support it.
equalizer_hwy::target_kernels select_channel_equalizer_hwy_target(const std::string& arch);

} // namespace ocudu
