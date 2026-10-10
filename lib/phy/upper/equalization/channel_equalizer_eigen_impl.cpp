// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "channel_equalizer_eigen_impl.h"
#include "channel_equalizer_generic_impl.h"
#include "equalize_mxn_driver.h"
#include "equalize_mxn_eigen.h"
#include "equalize_zf_1xn.h"
#include "equalize_zf_2xn.h"
#include "ocudu/adt/format.h"

using namespace ocudu;

template <unsigned NofLayers, unsigned NofPorts>
static void equalize_mxn(channel_equalizer_algorithm_type      type,
                         span<cf_t>                            eq_symbols,
                         span<float>                           noise_vars,
                         const re_buffer_reader<cbf16_t>&      ch_symbols,
                         const channel_equalizer::ch_est_list& ch_estimates,
                         float                                 noise_var_est,
                         float                                 tx_scaling)
{
  if constexpr (NofLayers == 2) {
    // The closed-form two-layer ZF is faster than solving the system with Eigen.
    if (type == channel_equalizer_algorithm_type::zf) {
      equalize_zf_2xn<NofPorts>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      return;
    }
  }

  if (type == channel_equalizer_algorithm_type::mmse) {
    equalize_mxn_driver<NofLayers, NofPorts>(
        eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling, [](auto&&... args) {
          equalize_mxn_eigen<NofLayers, NofPorts, true>(args...);
        });
    return;
  }
  equalize_mxn_driver<NofLayers, NofPorts>(
      eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling, [](auto&&... args) {
        equalize_mxn_eigen<NofLayers, NofPorts, false>(args...);
      });
}

template <unsigned NofPorts>
static void equalize_mxn(unsigned                              nof_layers,
                         channel_equalizer_algorithm_type      type,
                         span<cf_t>                            eq_symbols,
                         span<float>                           noise_vars,
                         const re_buffer_reader<cbf16_t>&      ch_symbols,
                         const channel_equalizer::ch_est_list& ch_estimates,
                         float                                 noise_var_est,
                         float                                 tx_scaling)
{
  switch (nof_layers) {
    case 2:
      equalize_mxn<2, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
      return;
    case 3:
      if constexpr (NofPorts >= 3) {
        equalize_mxn<3, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    case 4:
      if constexpr (NofPorts >= 4) {
        equalize_mxn<4, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    case 5:
      if constexpr (NofPorts >= 5) {
        equalize_mxn<5, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    case 6:
      if constexpr (NofPorts >= 6) {
        equalize_mxn<6, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    case 7:
      if constexpr (NofPorts >= 7) {
        equalize_mxn<7, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    case 8:
      if constexpr (NofPorts >= 8) {
        equalize_mxn<8, NofPorts>(type, eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
        return;
      }
      break;
    default:
      break;
  }

  ocudu_assertion_failure(
      "Invalid combination of channel spatial topology (i.e., {} Rx ports, {} Tx layers).", NofPorts, nof_layers);
}

bool channel_equalizer_eigen_impl::is_supported(unsigned nof_ports, unsigned nof_layers)
{
  return channel_equalizer_generic_impl::is_supported(type, nof_ports, nof_layers);
}

void channel_equalizer_eigen_impl::equalize(span<cf_t>                       eq_symbols,
                                            span<float>                      eq_noise_vars,
                                            const re_buffer_reader<cbf16_t>& ch_symbols,
                                            const ch_est_list&               ch_estimates,
                                            span<const float>                noise_var_estimates,
                                            float                            tx_scaling)
{
  channel_equalizer_generic_impl::assert_sizes(
      eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates);

  ocudu_assert(tx_scaling > 0, "Tx scaling factor must be positive.");

  unsigned nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned nof_tx_layers = ch_estimates.get_nof_tx_layers();

  // For a single layer, and including scaling for better LLR calculation, the MMSE equalizer is equivalent to the ZF
  // one.
  if (nof_tx_layers == 1) {
    equalize_zf_single_tx_layer_reduction<channel_equalizer_generic_impl::max_nof_ports>(
        eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, tx_scaling);
    return;
  }

  // Select the most pessimistic noise variance.
  float noise_var = *std::max_element(noise_var_estimates.begin(), noise_var_estimates.end());

  switch (nof_rx_ports) {
    case 2:
      equalize_mxn<2>(nof_tx_layers, type, eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    case 4:
      equalize_mxn<4>(nof_tx_layers, type, eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    case 8:
      equalize_mxn<8>(nof_tx_layers, type, eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    default:
      break;
  }

  ocudu_assertion_failure(
      "Invalid combination of channel spatial topology (i.e., {} Rx ports, {} Tx layers) and algorithm (i.e., {}).",
      nof_rx_ports,
      nof_tx_layers,
      to_string(type));
}
