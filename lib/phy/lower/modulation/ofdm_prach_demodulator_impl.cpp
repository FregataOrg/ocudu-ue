// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ofdm_prach_demodulator_impl.h"
#include "prach_occasion_geometry.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/copy.h"
#include "ocudu/ocuduvec/sc_prod.h"
#include "ocudu/ran/resource_block.h"

using namespace ocudu;

void ofdm_prach_demodulator_impl::demodulate(prach_buffer&                                buffer,
                                             span<const ci16_t>                           input,
                                             const ofdm_prach_demodulator::configuration& config)
{
  // Deduce PUSCH subcarrier spacing.
  subcarrier_spacing pusch_scs = to_subcarrier_spacing(config.slot.numerology());

  // Validate configuration.
  if (is_short_preamble(config.format)) {
    unsigned prach_window_length =
        get_prach_window_duration(config.format, pusch_scs, config.start_symbol, config.nof_td_occasions)
            .to_samples(srate.to_Hz());
    ocudu_assert(input.size() >= prach_window_length,
                 "The number of input samples (i.e., {}) must be equal to or greater than the PRACH window (i.e., {}).",
                 input.size(),
                 prach_window_length);
    ocudu_assert(config.nof_td_occasions > 0, "The number of time-domain occasions must be greater than 0.");
  } else {
    ocudu_assert(config.nof_td_occasions == 1, "Long preambles only support one occasion.");
  }
  ocudu_assert(config.nof_td_occasions <= buffer.get_max_nof_td_occasions(),
               "The number of time-domain occasions (i.e., {}) exceeds the buffer maximum number of "
               "time-domain occasions (i.e., {}).",
               config.nof_td_occasions,
               buffer.get_max_nof_td_occasions());
  ocudu_assert(config.nof_fd_occasions <= buffer.get_max_nof_fd_occasions(),
               "The number of frequency-domain occasions (i.e., {}) exceeds the buffer maximum number of "
               "frequency-domain occasions (i.e., {}).",
               config.nof_fd_occasions,
               buffer.get_max_nof_fd_occasions());
  ocudu_assert(config.port < buffer.get_max_nof_ports(),
               "The port identifier (i.e., {}) exceeds the maximum number of PRACH buffer ports (i.e., {}).",
               config.port,
               buffer.get_max_nof_ports());

  for (unsigned i_td_occasion = 0; i_td_occasion != config.nof_td_occasions; ++i_td_occasion) {
    prach_occasion_geometry geometry = get_prach_occasion_geometry(config, srate, i_td_occasion);

    // Select view of the input samples for the occasion.
    span<const ci16_t> input_occasion = input.subspan(geometry.sample_offset, geometry.nof_samples);

    dft_processor& dft             = *dft_processors[geometry.scs];
    unsigned       ofdm_symbol_len = geometry.dft_size;

    // Make sure the number of occasions and symbols fit in the buffer.
    ocudu_assert(geometry.nof_symbols <= buffer.get_max_nof_symbols(),
                 "The number of symbols (i.e., {}) must be less than or equal to the maximum number of symbols of the "
                 "buffer (i.e., {}).",
                 geometry.nof_symbols,
                 buffer.get_max_nof_symbols());

    // Process each PRACH symbol.
    for (unsigned i_symbol = 0; i_symbol != geometry.nof_symbols; ++i_symbol) {
      // Load symbol time-domain in the DFT.
      ocuduvec::convert(
          dft.get_input(),
          input_occasion.subspan(geometry.cyclic_prefix_length + ofdm_symbol_len * i_symbol, ofdm_symbol_len),
          ocuduvec::scaling_factor_ci16_to_cf);

      // Perform DFT.
      span<const cf_t> dft_output = dft.run();

      // For each frequency-domain occasion.
      for (unsigned i_fd_occasion = 0; i_fd_occasion != config.nof_fd_occasions; ++i_fd_occasion) {
        // Calculate initial subcarrier.
        unsigned k_start = get_prach_initial_subcarrier(geometry, config.rb_offset, i_fd_occasion);

        // Select destination PRACH symbol in the buffer.
        span<cbf16_t> prach_symbol = buffer.get_symbol(config.port, i_td_occasion, i_fd_occasion, i_symbol);

        // Create views of the lower and upper grid.
        span<const cf_t> lower_grid = dft_output.last(geometry.prach_grid_size / 2);
        span<const cf_t> upper_grid = dft_output.first(geometry.prach_grid_size / 2);

        // If the sequence map starts at the lower half of the frequency band.
        if (k_start < geometry.prach_grid_size / 2) {
          // Number of subcarrier to fill in the lower half of the grid.
          unsigned N = std::min(geometry.prach_grid_size / 2 - k_start, geometry.sequence_length);

          // Copy first N subcarriers of the sequence in the lower half grid.
          ocuduvec::sc_prod(prach_symbol.first(N), lower_grid.subspan(k_start, N), geometry.dft_scale);

          // Copy the remainder of the sequence in the upper half grid.
          ocuduvec::sc_prod(prach_symbol.last(geometry.sequence_length - N),
                            upper_grid.first(geometry.sequence_length - N),
                            geometry.dft_scale);
        } else {
          ocuduvec::sc_prod(prach_symbol,
                            upper_grid.subspan(k_start - geometry.prach_grid_size / 2, geometry.sequence_length),
                            geometry.dft_scale);
        }
      }
    }
  }
}
