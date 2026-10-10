// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalizer implementation for the Zero Forcing and the Minimum Mean Square Error.

#include "channel_equalizer_generic_impl.h"
#include "equalize_mmse_mxn_simd.h"
#include "equalize_mxn_driver.h"
#include "equalize_zf_1xn.h"
#include "equalize_zf_2xn.h"
#include "equalize_zf_mxn_simd.h"
#include "ocudu/adt/format.h"
#include "ocudu/adt/interval.h"
#include "ocudu/phy/support/re_buffer.h"

using namespace ocudu;

void channel_equalizer_generic_impl::assert_sizes(span<const cf_t>                      eq_symbols,
                                                  span<const float>                     eq_noise_vars,
                                                  const re_buffer_reader<cbf16_t>&      ch_symbols,
                                                  const channel_equalizer::ch_est_list& ch_estimates,
                                                  span<const float>                     noise_var_estimates)
{
  // Rx symbols dimensions.
  unsigned ch_symb_nof_re       = ch_symbols.get_nof_re();
  unsigned ch_symb_nof_rx_ports = ch_symbols.get_nof_slices();

  // Output symbols dimensions.
  unsigned eq_symb_nof_re = eq_symbols.size();

  // Noise var estimates dimensions.
  unsigned nvar_ests_nof_rx_ports = noise_var_estimates.size();

  // Output noise vars dimensions.
  unsigned eq_nvars_nof_re = eq_noise_vars.size();

  // Channel estimates dimensions.
  unsigned ch_ests_nof_re        = ch_estimates.get_nof_re();
  unsigned ch_ests_nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned ch_ests_nof_tx_layers = ch_estimates.get_nof_tx_layers();

  // Assert that the number of Resource Elements is the same for both inputs.
  ocudu_assert(ch_symb_nof_re == ch_ests_nof_re,
               "The number of channel estimates (i.e., {}) is not equal to the number of input RE (i.e., {}).",
               ch_symb_nof_re,
               ch_ests_nof_re);

  // Assert that the number of Resource Elements is the same for both outputs.
  ocudu_assert(eq_symb_nof_re == eq_nvars_nof_re,
               "The number of equalized RE (i.e., {}) is not equal to the number of noise variances (i.e., {}).",
               eq_symb_nof_re,
               eq_nvars_nof_re);

  // Assert that the number of receive ports is within the valid range.
  static constexpr interval<unsigned, true> nof_rx_ports_range(1, channel_equalizer_generic_impl::max_nof_ports);
  ocudu_assert(nof_rx_ports_range.contains(ch_ests_nof_rx_ports),
               "The number of receive ports (i.e., {}) must be in the range {}.",
               ch_ests_nof_rx_ports,
               nof_rx_ports_range);

  // Assert that the number of receive ports matches.
  ocudu_assert((ch_ests_nof_rx_ports == ch_symb_nof_rx_ports) && (ch_ests_nof_rx_ports == nvar_ests_nof_rx_ports),
               "Number of Rx ports does not match: \n"
               "Received symbols Rx ports:\t {}\n"
               "Noise variance estimates Rx ports: \t {}\n"
               "Channel estimates Rx ports:\t {}",
               ch_symb_nof_rx_ports,
               nvar_ests_nof_rx_ports,
               ch_ests_nof_rx_ports);

  // Assert that the number of transmit layers matches.
  ocudu_assert(ch_ests_nof_re * ch_ests_nof_tx_layers == eq_symb_nof_re,
               "The number of channel estimates (i.e., {}) and number of layers (i.e., {}) is not consistent with the "
               "number of equalized RE (i.e., {}).",
               ch_ests_nof_re,
               ch_ests_nof_tx_layers,
               eq_symb_nof_re);
}

template <unsigned NofLayers, unsigned NofPorts>
static void equalize_zf_mxn(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_mxn_driver<NofLayers, NofPorts>(
      eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling, [](auto&&... args) {
        equalize_zf_mxn_simd<NofLayers, NofPorts>(args...);
      });
}

template <unsigned NofLayers, unsigned NofPorts>
static void equalize_mmse_mxn(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mxn_driver<NofLayers, NofPorts>(
      eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling, [](auto&&... args) {
        equalize_mmse_mxn_simd<NofLayers, NofPorts>(args...);
      });
}

static void equalize_zf_3x4(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<3, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_4x4(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<4, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_3x8(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<3, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_zf_4x8(span<cf_t>                            eq_symbols,
                            span<float>                           noise_vars,
                            const re_buffer_reader<cbf16_t>&      ch_symbols,
                            const channel_equalizer::ch_est_list& ch_estimates,
                            float                                 noise_var_est,
                            float                                 tx_scaling)
{
  equalize_zf_mxn<4, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_2x2(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<2, 2>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_2x4(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<2, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_3x4(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<3, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_4x4(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<4, 4>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_2x8(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<2, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_3x8(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<3, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

static void equalize_mmse_4x8(span<cf_t>                            eq_symbols,
                              span<float>                           noise_vars,
                              const re_buffer_reader<cbf16_t>&      ch_symbols,
                              const channel_equalizer::ch_est_list& ch_estimates,
                              float                                 noise_var_est,
                              float                                 tx_scaling)
{
  equalize_mmse_mxn<4, 8>(eq_symbols, noise_vars, ch_symbols, ch_estimates, noise_var_est, tx_scaling);
}

bool channel_equalizer_generic_impl::is_supported(channel_equalizer_algorithm_type algorithm,
                                                  unsigned                         nof_ports,
                                                  unsigned                         nof_layers)
{
  // Only one, two and four ports are currently supported.
  if ((nof_ports != 1) && (nof_ports != 2) && (nof_ports != 4) && (nof_ports != 8)) {
    return false;
  }

  // The number of layers cannot be greater than the number of ports.
  if (nof_ports < nof_layers) {
    return false;
  }

  // ZF and MMSE algorithms support from one to eight layers.
  static constexpr interval<unsigned, true> nof_layers_range(1, 8);
  return nof_layers_range.contains(nof_layers);
}

bool channel_equalizer_generic_impl::is_supported(unsigned nof_ports, unsigned nof_layers)
{
  return is_supported(type, nof_ports, nof_layers);
}

void channel_equalizer_generic_impl::equalize(span<cf_t>                       eq_symbols,
                                              span<float>                      eq_noise_vars,
                                              const re_buffer_reader<cbf16_t>& ch_symbols,
                                              const ch_est_list&               ch_estimates,
                                              span<const float>                noise_var_estimates,
                                              float                            tx_scaling)
{
  // Make sure that the input and output symbol lists and channel estimate dimensions are valid.
  assert_sizes(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates);

  ocudu_assert(tx_scaling > 0, "Tx scaling factor must be positive.");

  // Channel dimensions.
  unsigned nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned nof_tx_layers = ch_estimates.get_nof_tx_layers();

  // Select the most pessimistic noise variance.
  float noise_var = *std::max_element(noise_var_estimates.begin(), noise_var_estimates.end());

  // Zero Forcing algorithm.
  if (type == channel_equalizer_algorithm_type::zf) {
    // Single transmit layer and any number of receive ports.
    if (nof_tx_layers == 1) {
      equalize_zf_single_tx_layer_reduction<max_nof_ports>(
          eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, tx_scaling);
      return;
    }

    // Two transmit layers and two receive ports.
    if ((nof_rx_ports == 2) && (nof_tx_layers == 2)) {
      equalize_zf_2xn<2>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    }

    // Four receive ports.
    if (nof_rx_ports == 4) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_zf_2xn<4>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_zf_3x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_zf_4x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }
    }

    // Eight receive ports.
    if (nof_rx_ports == 8) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_zf_2xn<8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_zf_3x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_zf_4x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Five to eight transmit layers.
      switch (nof_tx_layers) {
        case 5:
          equalize_zf_mxn<5, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 6:
          equalize_zf_mxn<6, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 7:
          equalize_zf_mxn<7, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 8:
          equalize_zf_mxn<8, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        default:
          break;
      }
    }
  }

  // Minimum Mean Square Error algorithm.
  if (type == channel_equalizer_algorithm_type::mmse) {
    // Single transmit layer and any number of receive ports.
    if (nof_tx_layers == 1) {
      // For one Tx layer, and including scaling for better LLR calculation, the MMSE equalizer is equivalent to the ZF
      // one.
      equalize_zf_single_tx_layer_reduction<max_nof_ports>(
          eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var_estimates, tx_scaling);
      return;
    }

    // Two transmit layers and two receive ports.
    if ((nof_rx_ports == 2) && (nof_tx_layers == 2)) {
      equalize_mmse_2x2(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
      return;
    }

    // Four receive ports.
    if (nof_rx_ports == 4) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_mmse_2x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_mmse_3x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_mmse_4x4(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }
    }

    // Eight receive ports.
    if (nof_rx_ports == 8) {
      // Two transmit layers.
      if (nof_tx_layers == 2) {
        equalize_mmse_2x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Three transmit layers.
      if (nof_tx_layers == 3) {
        equalize_mmse_3x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Four transmit layer.
      if (nof_tx_layers == 4) {
        equalize_mmse_4x8(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
        return;
      }

      // Five to eight transmit layers.
      switch (nof_tx_layers) {
        case 5:
          equalize_mmse_mxn<5, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 6:
          equalize_mmse_mxn<6, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 7:
          equalize_mmse_mxn<7, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        case 8:
          equalize_mmse_mxn<8, 8>(eq_symbols, eq_noise_vars, ch_symbols, ch_estimates, noise_var, tx_scaling);
          return;
        default:
          break;
      }
    }
  }

  ocudu_assertion_failure(
      "Invalid combination of channel spatial topology (i.e., {} Rx ports, {} Tx layers) and algorithm (i.e., {}).",
      ch_estimates.get_nof_rx_ports(),
      ch_estimates.get_nof_tx_layers(),
      to_string(type));
}
