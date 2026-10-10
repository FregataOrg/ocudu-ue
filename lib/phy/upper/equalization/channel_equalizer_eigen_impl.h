// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalizer implementation using the Eigen library for the MIMO linear algebra.
/// > https://libeigen.gitlab.io/

#pragma once

#include "ocudu/phy/upper/equalization/channel_equalizer.h"
#include "ocudu/phy/upper/equalization/channel_equalizer_algorithm_type.h"

namespace ocudu {

/// \brief Channel equalizer for the Zero Forcing and the MMSE algorithms based on Eigen.
///
/// Single layer channels use maximum ratio combining and two-layer ZF uses the closed-form inverse of the generic
/// equalizer. The other multiple layer channels solve the linear system with Eigen matrices of SIMD registers.
class channel_equalizer_eigen_impl : public channel_equalizer
{
public:
  /// Creates the equalizer for the given algorithm.
  explicit channel_equalizer_eigen_impl(channel_equalizer_algorithm_type type_) : type(type_) {}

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
};

} // namespace ocudu
