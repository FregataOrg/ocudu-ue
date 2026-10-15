// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Channel equalizer based on Google Highway: input validation and selection of the target.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#include "channel_equalizer_hwy_impl.h"
#include "hwy/targets.h"
#include "ocudu/adt/format.h"
#include "ocudu/ocuduvec/fill.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/phy/support/re_buffer.h"
#include <algorithm>
#include <cmath>
#include <utility>

using namespace ocudu;
using namespace equalizer_hwy;

namespace {

/// \brief Architecture names and the kernels of their Highway target.
///
/// The name auto, which is not listed, selects the best target that the CPU supports.
const std::pair<const char*, target_kernels (*)()> architectures[] = {
#if HWY_ARCH_X86
    {"avx2", &get_target_kernels_avx2},
    {"avx512", &get_target_kernels_avx512},
    {"znver4", &get_target_kernels_znver4},
    {"sapphirerapids", &get_target_kernels_sapphirerapids},
    {"native", &get_target_kernels_native},
#elif HWY_ARCH_ARM_A64
    {"neon", &get_target_kernels_neon},
    {"native", &get_target_kernels_native},
#endif // HWY_ARCH_X86
};

/// Fills the outputs with zero symbols and infinite noise variances.
void fill_invalid(span<cf_t> eq_symbols, span<float> eq_noise_vars)
{
  ocuduvec::zero(eq_symbols);
  ocuduvec::fill(eq_noise_vars, std::numeric_limits<float>::infinity());
}

/// Determines whether a noise variance is positive and finite.
bool is_valid_noise_var(float noise_var)
{
  return (noise_var > 0) && (noise_var < std::numeric_limits<float>::infinity());
}

} // namespace

target_kernels ocudu::select_channel_equalizer_hwy_target(const std::string& arch)
{
  int64_t supported = hwy::SupportedTargets();

  // The best compiled target that the CPU supports. The best target has the lowest value.
  if (arch == "auto") {
    target_kernels best = {};
    for (const auto& [name, get_kernels] : architectures) {
      target_kernels kernels = get_kernels();
      if ((kernels.target != 0) && ((supported & kernels.target) != 0) &&
          ((best.target == 0) || (kernels.target < best.target))) {
        best = kernels;
      }
    }
    return best;
  }

  for (const auto& [name, get_kernels] : architectures) {
    if (arch == name) {
      target_kernels kernels = get_kernels();
      return ((supported & kernels.target) != 0) ? kernels : target_kernels{};
    }
  }
  return {};
}

bool channel_equalizer_hwy_impl::is_supported(unsigned nof_ports, unsigned nof_layers)
{
  // The kernels support one, two, four and eight receive ports, and from one to eight layers. The number of layers
  // cannot be greater than the number of ports.
  bool ports_supported = (nof_ports == 1) || (nof_ports == 2) || (nof_ports == 4) || (nof_ports == max_nof_ports);
  return ports_supported && (nof_layers >= 1) && (nof_layers <= max_nof_layers) && (nof_layers <= nof_ports);
}

void channel_equalizer_hwy_impl::equalize(span<cf_t>                       eq_symbols,
                                          span<float>                      eq_noise_vars,
                                          const re_buffer_reader<cbf16_t>& ch_symbols,
                                          const ch_est_list&               ch_estimates,
                                          span<const float>                noise_var_estimates,
                                          float                            tx_scaling)
{
  unsigned nof_re        = ch_symbols.get_nof_re();
  unsigned nof_rx_ports  = ch_estimates.get_nof_rx_ports();
  unsigned nof_tx_layers = ch_estimates.get_nof_tx_layers();

  ocudu_assert(ch_estimates.get_nof_re() == nof_re,
               "The number of channel estimates (i.e., {}) is not equal to the number of input RE (i.e., {}).",
               ch_estimates.get_nof_re(),
               nof_re);
  ocudu_assert((ch_symbols.get_nof_slices() == nof_rx_ports) && (noise_var_estimates.size() == nof_rx_ports),
               "Number of Rx ports does not match: received symbols {}, noise variance estimates {}, channel "
               "estimates {}.",
               ch_symbols.get_nof_slices(),
               noise_var_estimates.size(),
               nof_rx_ports);
  ocudu_assert((eq_symbols.size() == nof_re * nof_tx_layers) && (eq_noise_vars.size() == nof_re * nof_tx_layers),
               "The equalized symbols (i.e., {}) and noise variances (i.e., {}) must have {} RE for each of the {} "
               "layers.",
               eq_symbols.size(),
               eq_noise_vars.size(),
               nof_re,
               nof_tx_layers);
  ocudu_assert(tx_scaling > 0, "Tx scaling factor must be positive.");
  ocudu_assert(is_supported(nof_rx_ports, nof_tx_layers),
               "Invalid combination of channel spatial topology (i.e., {} Rx ports, {} Tx layers) and algorithm (i.e., "
               "{}).",
               nof_rx_ports,
               nof_tx_layers,
               to_string(type));

  equalize_args args = {};
  args.eq_symbols    = eq_symbols.data();
  args.eq_noise_vars = eq_noise_vars.data();
  args.nof_re        = nof_re;
  args.nof_layers    = nof_tx_layers;
  args.mmse          = (type == channel_equalizer_algorithm_type::mmse);
  args.tx_scaling    = tx_scaling;

  if (nof_tx_layers == 1) {
    // Single layer: keep only the receive ports with a valid noise variance. For one layer, and including scaling for
    // better LLR calculation, the MMSE equalizer is equivalent to the ZF one.
    for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
      if (is_valid_noise_var(noise_var_estimates[i_port])) {
        args.ch_symbols[args.nof_ports]      = ch_symbols.get_slice(i_port).data();
        args.ch_estimates[args.nof_ports][0] = ch_estimates.get_channel(i_port, 0).data();
        args.port_noise_vars[args.nof_ports] = noise_var_estimates[i_port];
        ++args.nof_ports;
      }
    }

    if (args.nof_ports == 0) {
      fill_invalid(eq_symbols, eq_noise_vars);
      return;
    }

    kernels.equalize(args);
    return;
  }

  // Multiple layers: select the most pessimistic noise variance, and skip the processing if it is NaN, infinity or
  // negative.
  float noise_var = *std::max_element(noise_var_estimates.begin(), noise_var_estimates.end());
  if (!std::isnormal(noise_var) || (noise_var < 0.0F)) {
    fill_invalid(eq_symbols, eq_noise_vars);
    return;
  }

  args.nof_ports = nof_rx_ports;
  args.noise_var = noise_var;
  for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
    args.ch_symbols[i_port] = ch_symbols.get_slice(i_port).data();
    for (unsigned i_layer = 0; i_layer != nof_tx_layers; ++i_layer) {
      args.ch_estimates[i_port][i_layer] = ch_estimates.get_channel(i_port, i_layer).data();
    }
  }

  kernels.equalize(args);
}
