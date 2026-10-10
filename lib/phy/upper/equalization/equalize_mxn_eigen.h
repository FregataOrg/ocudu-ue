// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Zero Forcing and MMSE equalization kernels for MIMO channels written with Eigen.

#pragma once

#include "simd_eigen_scalar.h"
#include <eigen3/Eigen/LU>

#if OCUDU_SIMD_CF_SIZE

namespace ocudu {

/// \brief Equalizes \c OCUDU_SIMD_CF_SIZE resource elements of a \c NofPorts by \c NofLayers MIMO channel.
///
/// The ZF estimate is \f$\hat{x} = G^{-1} H^H y\f$ with \f$G = H^H H\f$, and the MMSE estimate uses
/// \f$G = H^H H + \sigma^2 I\f$. The MMSE estimate is scaled by \f$1 / (1 - \sigma^2 G^{-1}_{l,l})\f$, the inverse of
/// the diagonal of \f$G^{-1} H^H H\f$, so that each layer has unit gain.
///
/// Resource elements whose Gram matrix is not invertible, or whose channel has a zero column, produce a zero symbol and
/// an infinite noise variance on every layer.
///
/// \tparam NofLayers          Number of transmit layers.
/// \tparam NofPorts           Number of receive ports.
/// \tparam Mmse               Selects MMSE if \c true, otherwise ZF.
/// \param[out] eq_symbols     Equalized symbols.
/// \param[out] noise_vars     Post-equalization noise variances.
/// \param[in]  ch_symbols     Received symbols.
/// \param[in]  h              Channel coefficients.
/// \param[in]  noise_var_est  Noise variance estimate common to all receive ports.
template <unsigned NofLayers, unsigned NofPorts, bool Mmse>
void equalize_mxn_eigen(simd_cf_t eq_symbols[NofLayers],
                        simd_f_t  noise_vars[NofLayers],
                        simd_cf_t ch_symbols[NofPorts],
                        simd_cf_t h[NofPorts][NofLayers],
                        float     noise_var_est)
{
  using channel_matrix = Eigen::Matrix<eigen_simd_cf, NofPorts, NofLayers>;
  using gram_matrix    = Eigen::Matrix<eigen_simd_cf, NofLayers, NofLayers>;
  using port_vector    = Eigen::Matrix<eigen_simd_cf, NofPorts, 1>;
  using layer_vector   = Eigen::Matrix<eigen_simd_cf, NofLayers, 1>;
  using layer_array    = Eigen::Array<eigen_simd_f, NofLayers, 1>;

  const simd_f_t  zero      = ocudu_simd_f_zero();
  const simd_f_t  infinity  = ocudu_simd_f_set1(std::numeric_limits<float>::infinity());
  const simd_f_t  noise_var = ocudu_simd_f_set1(noise_var_est);
  const simd_cf_t cf_zero   = ocudu_simd_cf_zero();

  channel_matrix H;
  port_vector    y;
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    y(i_port) = ch_symbols[i_port];
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      H(i_port, i_layer) = h[i_port][i_layer];
    }
  }

  gram_matrix G = H.adjoint().lazyProduct(H);

  simd_sel_t isnormal_mask = ocudu_simd_sel_set_ones();
  if constexpr (Mmse) {
    // The noise term makes G invertible, so a zero channel column has to be detected before adding it.
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      isnormal_mask =
          ocudu_simd_sel_and(isnormal_mask, ocudu_simd_f_max(ocudu_simd_cf_re(G(i_layer, i_layer).v), zero));
      G(i_layer, i_layer) += eigen_simd_cf(eigen_simd_f(noise_var));
    }
  }

  // Const so that real() reads through the coefficient accessor rather than reinterpreting the complex storage.
  const gram_matrix G_inv = simd_matrix_inverse(G);
  layer_vector      x     = G_inv.lazyProduct(H.adjoint().lazyProduct(y));

  // The diagonal of the inverse of a Hermitian positive definite matrix is real and positive. A singular G yields NaN
  // or infinite values, which fail one of the two comparisons.
  layer_array g_inv_diag = G_inv.diagonal().real().array();
  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    isnormal_mask = ocudu_simd_sel_and(isnormal_mask, ocudu_simd_f_max(g_inv_diag(i_layer).v, zero));
    isnormal_mask = ocudu_simd_sel_and(isnormal_mask, ocudu_simd_f_max(infinity, g_inv_diag(i_layer).v));
  }

  layer_array nvar;
  if constexpr (Mmse) {
    // diag(G^-1 H^H H) = diag(G^-1 (G - noise_var I)) = 1 - noise_var diag(G^-1).
    layer_array gain_rcp = (eigen_simd_f(1.0F) - eigen_simd_f(noise_var) * g_inv_diag).inverse();
    x                    = gain_rcp.matrix().asDiagonal() * x;
    nvar                 = gain_rcp - eigen_simd_f(1.0F);
  } else {
    nvar = eigen_simd_f(noise_var) * g_inv_diag;
  }

  for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
    eq_symbols[i_layer] = ocudu_simd_cf_select(cf_zero, x(i_layer).v, isnormal_mask);
    noise_vars[i_layer] = ocudu_simd_f_select(infinity, nvar(i_layer).v, isnormal_mask);
  }
}

} // namespace ocudu

#endif // OCUDU_SIMD_CF_SIZE
