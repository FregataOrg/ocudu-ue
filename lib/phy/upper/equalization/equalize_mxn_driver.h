// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Driver that feeds MIMO equalization kernels with batches of SIMD registers.

#pragma once

#include "interleave_layers.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/simd.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/support/re_buffer.h"
#include "ocudu/phy/upper/equalization/channel_equalizer.h"

namespace ocudu {

#if OCUDU_SIMD_CF_SIZE

/// \brief Equalizes a MIMO channel by applying a SIMD kernel to batches of \c OCUDU_SIMD_CF_SIZE resource elements.
///
/// The kernel is invoked as <tt>kernel(eq_symbols[NofLayers], noise_vars[NofLayers], ch_symbols[NofPorts],
/// h[NofPorts][NofLayers], noise_var_est)</tt> with \c simd_cf_t and \c simd_f_t arrays.
///
/// \tparam NofLayers         Number of transmit layers.
/// \tparam NofPorts          Number of receive ports.
/// \param[out] eq_symbols    Equalized symbols, interleaved by layer.
/// \param[out] noise_vars    Post-equalization noise variances, interleaved by layer.
/// \param[in]  ch_symbols    Received symbols.
/// \param[in]  ch_estimates  Channel estimates.
/// \param[in]  noise_var_est Noise variance estimate common to all receive ports.
/// \param[in]  tx_scaling    Transmission gain scaling factor.
/// \param[in]  kernel        Equalization kernel. A lambda, unlike a function reference, lets the compiler inline it.
template <unsigned NofLayers, unsigned NofPorts, typename Kernel>
void equalize_mxn_driver(span<cf_t>                            eq_symbols,
                         span<float>                           noise_vars,
                         const re_buffer_reader<cbf16_t>&      ch_symbols,
                         const channel_equalizer::ch_est_list& ch_estimates,
                         float                                 noise_var_est,
                         float                                 tx_scaling,
                         Kernel&&                              kernel)
{
  unsigned i_re   = 0;
  unsigned nof_re = ch_symbols.get_nof_re();

  ocudu_assert(eq_symbols.size() == NofLayers * nof_re, "Invalid equalized symbol size.");
  ocudu_assert(noise_vars.size() == NofLayers * nof_re, "Invalid noise variance size.");
  ocudu_assert(ch_symbols.get_nof_slices() == NofPorts,
               "Invalid channel symbols number of ports (i.e., {}).",
               ch_symbols.get_nof_slices());
  ocudu_assert(ch_estimates.get_nof_rx_ports() == NofPorts,
               "Invalid channel estimates number of ports (i.e., {}).",
               ch_estimates.get_nof_rx_ports());
  ocudu_assert(ch_estimates.get_nof_tx_layers() == NofLayers,
               "Invalid channel estimates number of layers (i.e., {}).",
               ch_estimates.get_nof_tx_layers());

  // Skip processing if the noise variance is NaN, infinity or negative.
  if (!std::isnormal(noise_var_est) || (noise_var_est < 0.0F)) {
    ocuduvec::zero(eq_symbols);
    std::fill(noise_vars.begin(), noise_vars.end(), std::numeric_limits<float>::infinity());
    return;
  }

  // Extract views of input data.
  std::array<span<const cbf16_t>, NofPorts>                        ch_symbols_view;
  std::array<std::array<span<const cbf16_t>, NofLayers>, NofPorts> ch_estimates_view;
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    ch_symbols_view[i_port] = ch_symbols.get_slice(i_port);
    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      ch_estimates_view[i_port][i_layer] = ch_estimates.get_channel(i_port, i_layer);
    }
  }

  // Process entire batches of OCUDU_SIMD_CF_SIZE batches.
  for (unsigned nof_re_end = (nof_re / OCUDU_SIMD_CF_SIZE) * OCUDU_SIMD_CF_SIZE; i_re != nof_re_end;
       i_re += OCUDU_SIMD_CF_SIZE) {
    // Prepare channel matrix.
    simd_cf_t ch_symbols_re[NofPorts];
    simd_cf_t ch_estimates_re[NofPorts][NofLayers];
    for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
      ch_symbols_re[i_port] = ocudu_simd_loadu(&ch_symbols_view[i_port][i_re]);
      for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
        simd_cf_t ch_estimates_simd = ocudu_simd_loadu(&ch_estimates_view[i_port][i_layer][i_re]);
        ch_estimates_simd *= tx_scaling;
        ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
      }
    }

    simd_cf_t eq_symbols_re[NofLayers];
    simd_f_t  noise_vars_re[NofLayers];

    kernel(eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

    // Store results.
    interleave_layers_simd<NofLayers>(eq_symbols.subspan(i_re * NofLayers, OCUDU_SIMD_CF_SIZE * NofLayers),
                                      eq_symbols_re);
    interleave_layers_simd<NofLayers>(noise_vars.subspan(i_re * NofLayers, OCUDU_SIMD_F_SIZE * NofLayers),
                                      noise_vars_re);
  }

  // Calculate remainder number RE to process.
  nof_re = nof_re - i_re;

  // Prepare channel matrix.
  simd_cf_t ch_symbols_re[NofPorts];
  simd_cf_t ch_estimates_re[NofPorts][NofLayers];
  for (unsigned i_port = 0; i_port != NofPorts; ++i_port) {
    std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_symbols = {};
    ocuduvec::copy(span<cbf16_t>(temp_ch_symbols).first(nof_re), ch_symbols_view[i_port].last(nof_re));
    ch_symbols_re[i_port] = ocudu_simd_loadu(temp_ch_symbols.data());

    for (unsigned i_layer = 0; i_layer != NofLayers; ++i_layer) {
      std::array<cbf16_t, OCUDU_SIMD_CF_SIZE> temp_ch_estimates = {};
      ocuduvec::copy(span<cbf16_t>(temp_ch_estimates).first(nof_re), ch_estimates_view[i_port][i_layer].last(nof_re));

      simd_cf_t ch_estimates_simd = ocudu_simd_loadu(temp_ch_estimates.data());
      ch_estimates_simd *= tx_scaling;
      ch_estimates_re[i_port][i_layer] = ch_estimates_simd;
    }
  }

  simd_cf_t eq_symbols_re[NofLayers];
  simd_f_t  noise_vars_re[NofLayers];

  // Actual equalization.
  kernel(eq_symbols_re, noise_vars_re, ch_symbols_re, ch_estimates_re, noise_var_est);

  // Store results.
  interleave_layers_generic<NofLayers>(eq_symbols.subspan(i_re * NofLayers, nof_re * NofLayers), eq_symbols_re);
  interleave_layers_generic<NofLayers>(noise_vars.subspan(i_re * NofLayers, nof_re * NofLayers), noise_vars_re);
}

#endif // OCUDU_SIMD_CF_SIZE

} // namespace ocudu
