// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ofdm_prach_demodulator_cuda.h"
#include "prach_occasion_geometry.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/adt/pinned_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_prach_demodulator.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ocuduvec/conversion.h"
#include <atomic>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>

using namespace ocudu;

namespace {

/// \brief Longest a demodulation waits for the GPU before the occasion is given up.
///
/// It holds the thread the PRACH processor demodulates on, so it is kept below the slot the occasion
/// belongs to.
constexpr std::chrono::microseconds wait_timeout{1000};

/// \brief Demodulates the PRACH occasions of a slot on the GPU.
///
/// The demodulator holds the device memory and the transform plan of the occasion shape it was last
/// given, so a cell that keeps its shape allocates nothing after the first occasion.
///
/// The subcarriers are gathered into a block of device memory shaped as the frequency domain
/// occasions of 1 time domain occasion, and copied from there into the PRACH buffer. The paths that
/// write a buffer the device owns arrive with the resource grid device stager.
class ofdm_prach_demodulator_cuda : public ofdm_prach_demodulator
{
public:
  ofdm_prach_demodulator_cuda(sampling_rate                           srate_,
                              cuda::cuda_stream                       stream_,
                              cuda::cuda_event                        copied_,
                              std::unique_ptr<ofdm_prach_demodulator> fallback_) :
    logger(ocudulog::fetch_basic_logger("PHY")),
    srate(srate_),
    stream(std::move(stream_)),
    copied(std::move(copied_)),
    fallback(std::move(fallback_))
  {
    ocudu_assert(fallback, "Invalid fallback PRACH demodulator.");
  }

  // See interface for documentation.
  void demodulate(prach_buffer& buffer, span<const ci16_t> input, const configuration& config) override
  {
    // The occasions of a slot reach the device one after another, as the stream runs them anyway.
    std::lock_guard<std::mutex> lock(busy);

    for (unsigned i_td_occasion = 0; i_td_occasion != config.nof_td_occasions; ++i_td_occasion) {
      if (!demodulate_occasion(buffer, input, config, i_td_occasion)) {
        // An occasion the device refuses leaves the whole slot to the CPU, so that the buffer holds
        // the occasions of one demodulation or the other.
        fallback->demodulate(buffer, input, config);
        return;
      }
    }
  }

private:
  /// State one time domain occasion of a slot is demodulated with.
  struct occasion_state {
    /// Demodulator of the occasion.
    cuda::ofdm_prach_demodulator demodulator;
    /// Subcarriers of every frequency domain occasion and OFDM symbol, in device memory.
    cuda::device_vector<cbf16_t> d_grid;
    /// Page-locked block the subcarriers are copied out through.
    cuda::pinned_vector<cbf16_t> h_grid;
    /// Shape the blocks and the plan are sized for.
    std::optional<cuda::ofdm_prach_demodulator_config> configured_shape;
  };

  /// Demodulates one time domain occasion, and returns false if the device did not take it.
  bool demodulate_occasion(prach_buffer&        buffer,
                           span<const ci16_t>   input,
                           const configuration& config,
                           unsigned             i_td_occasion)
  {
    if ((config.nof_fd_occasions == 0) || (config.nof_fd_occasions > cuda::PRACH_DEMODULATOR_MAX_FD_OCCASIONS)) {
      return false;
    }

    prach_occasion_geometry geometry = get_prach_occasion_geometry(config, srate, i_td_occasion);
    if ((geometry.nof_symbols > buffer.get_max_nof_symbols()) ||
        (geometry.sequence_length > buffer.get_sequence_length()) ||
        (input.size() < geometry.sample_offset + geometry.nof_samples)) {
      return false;
    }

    // The occasions of a slot differ in shape, through the last one of a short preamble and through
    // the cyclic prefix a boundary of the subframe extends. Each of them keeps a state of its own,
    // so that the shape of an occasion holds from one slot to the next.
    if (occasions.size() <= i_td_occasion) {
      occasions.resize(i_td_occasion + 1);
    }
    occasion_state& state = occasions[i_td_occasion];

    cuda::ofdm_prach_demodulator_config occasion_config = make_config(geometry, config);
    if (!shape_is_configured(state, occasion_config) && !reserve(state, occasion_config)) {
      return false;
    }

    span<const ci16_t> input_occasion = input.subspan(geometry.sample_offset, geometry.nof_samples);

    span<cbf16_t>     device_grid(state.d_grid.data(), state.d_grid.size());
    cuda::cuda_result demodulated =
        state.demodulator.demodulate(device_grid, input_occasion, 1.0F / ocuduvec::scaling_factor_ci16_to_cf, stream);
    if (!demodulated.has_value()) {
      log_once(demodulated.error());
      state.configured_shape.reset();
      return false;
    }

    span<cbf16_t>     host_grid(state.h_grid.data(), state.h_grid.size());
    cuda::cuda_result queued = cuda::copy_to_host_async(host_grid, state.d_grid, stream);
    if (queued.has_value()) {
      queued = copied.record(stream);
    }
    if (!queued.has_value()) {
      log_once(queued.error());
      state.configured_shape.reset();
      return false;
    }

    cuda::cuda_result completed = copied.wait_for(wait_timeout);
    if (!completed.has_value()) {
      log_once(completed.error());
      state.configured_shape.reset();
      return false;
    }

    for (unsigned i_fd_occasion = 0; i_fd_occasion != config.nof_fd_occasions; ++i_fd_occasion) {
      for (unsigned i_symbol = 0; i_symbol != geometry.nof_symbols; ++i_symbol) {
        span<cbf16_t> prach_symbol = buffer.get_symbol(config.port, i_td_occasion, i_fd_occasion, i_symbol);
        unsigned      offset = i_fd_occasion * occasion_config.fd_occasion_stride + i_symbol * geometry.sequence_length;
        std::memcpy(prach_symbol.data(), state.h_grid.data() + offset, geometry.sequence_length * sizeof(cbf16_t));
      }
    }

    return true;
  }

  /// Builds the configuration of the time domain occasion the demodulation covers.
  cuda::ofdm_prach_demodulator_config make_config(const prach_occasion_geometry& geometry,
                                                  const configuration&           config) const
  {
    cuda::ofdm_prach_demodulator_config occasion_config = {};
    occasion_config.dft_size                            = geometry.dft_size;
    occasion_config.sequence_length                     = geometry.sequence_length;
    occasion_config.nof_symbols                         = geometry.nof_symbols;
    occasion_config.nof_fd_occasions                    = config.nof_fd_occasions;
    occasion_config.input_nof_samples                   = geometry.nof_samples;
    occasion_config.cyclic_prefix_length                = geometry.cyclic_prefix_length;
    occasion_config.prach_grid_size                     = geometry.prach_grid_size;
    occasion_config.dft_scale                           = geometry.dft_scale;

    // The subcarriers of an occasion are gathered one OFDM symbol after another, so that a symbol
    // lands where the PRACH buffer holds it.
    occasion_config.symbol_stride      = geometry.sequence_length;
    occasion_config.fd_occasion_stride = geometry.nof_symbols * geometry.sequence_length;

    for (unsigned i_fd_occasion = 0; i_fd_occasion != config.nof_fd_occasions; ++i_fd_occasion) {
      occasion_config.initial_subcarrier[i_fd_occasion] =
          get_prach_initial_subcarrier(geometry, config.rb_offset, i_fd_occasion);
    }

    return occasion_config;
  }

  /// Returns true if the state already holds the shape of the occasion.
  static bool shape_is_configured(const occasion_state&                      state,
                                  const cuda::ofdm_prach_demodulator_config& occasion_config)
  {
    if (!state.configured_shape.has_value()) {
      return false;
    }

    const cuda::ofdm_prach_demodulator_config& held = state.configured_shape.value();
    if ((held.dft_size != occasion_config.dft_size) || (held.sequence_length != occasion_config.sequence_length) ||
        (held.nof_symbols != occasion_config.nof_symbols) ||
        (held.nof_fd_occasions != occasion_config.nof_fd_occasions) ||
        (held.input_nof_samples != occasion_config.input_nof_samples) ||
        (held.cyclic_prefix_length != occasion_config.cyclic_prefix_length) ||
        (held.prach_grid_size != occasion_config.prach_grid_size) ||
        (held.symbol_stride != occasion_config.symbol_stride) ||
        (held.fd_occasion_stride != occasion_config.fd_occasion_stride) ||
        (held.dft_scale != occasion_config.dft_scale)) {
      return false;
    }

    for (unsigned i_fd_occasion = 0; i_fd_occasion != occasion_config.nof_fd_occasions; ++i_fd_occasion) {
      if (held.initial_subcarrier[i_fd_occasion] != occasion_config.initial_subcarrier[i_fd_occasion]) {
        return false;
      }
    }

    return true;
  }

  /// Takes the blocks and the transform plan one occasion of the given shape needs.
  bool reserve(occasion_state& state, const cuda::ofdm_prach_demodulator_config& occasion_config)
  {
    state.configured_shape.reset();

    if (!state.demodulator.is_valid()) {
      cuda::cuda_expected<cuda::ofdm_prach_demodulator> created = cuda::ofdm_prach_demodulator::create();
      if (!created.has_value()) {
        log_once(created.error());
        return false;
      }
      state.demodulator = std::move(created.value());
    }

    size_t nof_elements = static_cast<size_t>(occasion_config.nof_fd_occasions) * occasion_config.fd_occasion_stride;

    cuda::cuda_expected<cuda::device_vector<cbf16_t>> gathered = cuda::device_vector<cbf16_t>::create(nof_elements);
    if (!gathered.has_value()) {
      log_once(gathered.error());
      return false;
    }
    cuda::cuda_expected<cuda::pinned_vector<cbf16_t>> staging = cuda::pinned_vector<cbf16_t>::create(nof_elements);
    if (!staging.has_value()) {
      log_once(staging.error());
      return false;
    }

    cuda::cuda_result configured = state.demodulator.configure(occasion_config, stream);
    if (!configured.has_value()) {
      log_once(configured.error());
      return false;
    }

    state.d_grid           = std::move(gathered.value());
    state.h_grid           = std::move(staging.value());
    state.configured_shape = occasion_config;

    return true;
  }

  /// Logs the first error the demodulator reports, so a cell that keeps failing logs once.
  void log_once(const std::string& error)
  {
    if (!logged_error.exchange(true)) {
      logger.warning("The PRACH demodulation on the GPU failed, the lower PHY demodulates on the CPU: {}", error);
    }
  }

  ocudulog::basic_logger&                 logger;
  sampling_rate                           srate;
  std::mutex                              busy;
  cuda::cuda_stream                       stream;
  cuda::cuda_event                        copied;
  std::vector<occasion_state>             occasions;
  std::unique_ptr<ofdm_prach_demodulator> fallback;
  std::atomic<bool>                       logged_error{false};
};

} // namespace

bool ocudu::is_cuda_ofdm_prach_demodulator_available()
{
  return cuda::is_ofdm_prach_demodulator_available();
}

std::unique_ptr<ofdm_prach_demodulator>
ocudu::create_cuda_ofdm_prach_demodulator(sampling_rate srate, std::unique_ptr<ofdm_prach_demodulator> fallback)
{
  if (!cuda::is_ofdm_prach_demodulator_available() || (fallback == nullptr)) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::cuda_stream> stream = cuda::cuda_stream::create();
  if (!stream.has_value()) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::cuda_event> copied = cuda::cuda_event::create();
  if (!copied.has_value()) {
    return nullptr;
  }

  return std::make_unique<ofdm_prach_demodulator_cuda>(
      srate, std::move(stream.value()), std::move(copied.value()), std::move(fallback));
}
