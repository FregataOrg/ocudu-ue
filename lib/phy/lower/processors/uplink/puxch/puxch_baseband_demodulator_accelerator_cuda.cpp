// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../modulation/phase_compensation_lut.h"
#include "puxch_baseband_demodulator_accelerator.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/adt/pinned_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_symbol_demodulator.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ocuduvec/conversion.h"
#include <array>
#include <atomic>
#include <cstring>
#include <mutex>
#include <optional>
#include <vector>

using namespace ocudu;

namespace {

/// \brief Demodulates one OFDM symbol of every antenna port on the GPU.
///
/// The demodulator holds the device memory and the transform plan of the symbol shape it was last
/// given, so a cell that keeps its shape allocates nothing after the first symbol.
///
/// The subcarriers are extracted into a block of device memory shaped as the ports of one OFDM
/// symbol, and copied from there into the resource grid. The paths that write a grid the device owns
/// arrive with the resource grid device stager.
class puxch_baseband_demodulator_accelerator_cuda : public puxch_baseband_demodulator_accelerator
{
public:
  puxch_baseband_demodulator_accelerator_cuda(const puxch_baseband_demodulator_accelerator_config& config_,
                                              cuda::cuda_stream                                    stream_,
                                              cuda::ofdm_symbol_demodulator                        demodulator_,
                                              cuda::cuda_event                                     copied_) :
    logger(ocudulog::fetch_basic_logger("PHY")),
    config(config_),
    dft_size(config_.srate.get_dft_size(config_.scs)),
    nof_symbols_per_slot(get_nsymb_per_slot(config_.cp)),
    stream(std::move(stream_)),
    demodulator(std::move(demodulator_)),
    copied(std::move(copied_)),
    phase_table(config_.scs, config_.cp, dft_size, config_.center_freq_Hz, false),
    next_center_freq_Hz(config_.center_freq_Hz)
  {
  }

  // See interface for documentation.
  bool
  demodulate(resource_grid_writer& grid, const baseband_gateway_buffer_reader& samples, unsigned i_symbol_sf) override
  {
    // The OFDM symbols of a slot reach the device one after another, as the stream runs them anyway.
    std::lock_guard<std::mutex> lock(busy);

    if ((samples.get_nof_channels() != config.nof_ports) || (grid.get_nof_ports() < config.nof_ports)) {
      return false;
    }

    unsigned cyclic_prefix_length = config.cp.get_length(i_symbol_sf, config.scs).to_samples(config.srate.to_Hz());
    if ((samples.get_nof_samples() != cyclic_prefix_length + dft_size) ||
        (cyclic_prefix_length < config.nof_samples_window_offset)) {
      return false;
    }

    unsigned nof_subcarriers = grid.get_nof_subc();

    cuda::ofdm_symbol_demodulator_config symbol_config = make_config(nof_subcarriers);
    if (!shape_is_configured(symbol_config)) {
      if (!reserve(symbol_config)) {
        return false;
      }
    }

    // The transform window starts within the cyclic prefix, so that a delay spread shorter than the
    // offset leaves the window inside the OFDM symbol it belongs to.
    unsigned window_start = cyclic_prefix_length - config.nof_samples_window_offset;
    for (unsigned i_port = 0; i_port != config.nof_ports; ++i_port) {
      windows[i_port] = samples.get_channel_buffer(i_port).subspan(window_start, dft_size);
    }

    update_phase_table();
    phases[0] = phase_table.get_coefficient(i_symbol_sf);

    span<cbf16_t>     device_grid(d_grid.data(), d_grid.size());
    span<const cf_t>  phase_compensation(phases.data(), 1);
    cuda::cuda_result demodulated = demodulator.demodulate(device_grid,
                                                           span<const span<const ci16_t>>(windows),
                                                           phase_compensation,
                                                           1.0F / ocuduvec::scaling_factor_ci16_to_cf,
                                                           stream);
    if (!demodulated.has_value()) {
      log_once(demodulated.error());
      configured_shape.reset();
      return false;
    }

    span<cbf16_t>     host_grid(h_grid.data(), h_grid.size());
    cuda::cuda_result queued = cuda::copy_to_host_async(host_grid, d_grid, stream);
    if (queued.has_value()) {
      queued = copied.record(stream);
    }
    if (!queued.has_value()) {
      log_once(queued.error());
      configured_shape.reset();
      return false;
    }

    cuda::cuda_result completed = copied.wait_for(config.wait_timeout);
    if (!completed.has_value()) {
      log_once(completed.error());
      configured_shape.reset();
      return false;
    }

    unsigned i_symbol = i_symbol_sf % nof_symbols_per_slot;
    for (unsigned i_port = 0; i_port != config.nof_ports; ++i_port) {
      span<cbf16_t> symbol_view = grid.get_view(i_port, i_symbol);
      if (symbol_view.size() != nof_subcarriers) {
        return false;
      }
      std::memcpy(symbol_view.data(), h_grid.data() + i_port * nof_subcarriers, nof_subcarriers * sizeof(cbf16_t));
    }

    return true;
  }

  // See interface for documentation.
  void set_center_frequency(double center_freq_Hz) override
  {
    next_center_freq_Hz.store(center_freq_Hz, std::memory_order_relaxed);
  }

private:
  /// Builds the configuration of the OFDM symbol the demodulation covers.
  cuda::ofdm_symbol_demodulator_config make_config(unsigned nof_subcarriers) const
  {
    cuda::ofdm_symbol_demodulator_config symbol_config = {};
    symbol_config.dft_size                             = dft_size;
    symbol_config.nof_subcarriers                      = nof_subcarriers;
    symbol_config.nof_ports                            = config.nof_ports;
    symbol_config.nof_symbols                          = 1;
    symbol_config.grid_nof_subcarriers                 = nof_subcarriers;
    symbol_config.grid_nof_ports                       = config.nof_ports;
    symbol_config.grid_nof_symbols                     = 1;
    symbol_config.initial_grid_symbol                  = 0;
    symbol_config.window_offset                        = config.nof_samples_window_offset;
    symbol_config.dft_scale                            = config.scale;
    for (unsigned i_port = 0; i_port != config.nof_ports; ++i_port) {
      symbol_config.grid_ports[i_port] = i_port;
    }

    return symbol_config;
  }

  /// Returns true if the demodulator already holds the shape of the OFDM symbol.
  bool shape_is_configured(const cuda::ofdm_symbol_demodulator_config& symbol_config) const
  {
    if (!configured_shape.has_value()) {
      return false;
    }

    const cuda::ofdm_symbol_demodulator_config& held = configured_shape.value();

    return (held.dft_size == symbol_config.dft_size) && (held.nof_subcarriers == symbol_config.nof_subcarriers) &&
           (held.nof_ports == symbol_config.nof_ports) && (held.window_offset == symbol_config.window_offset) &&
           (held.dft_scale == symbol_config.dft_scale);
  }

  /// Takes the blocks and the transform plan one OFDM symbol of the given shape needs.
  bool reserve(const cuda::ofdm_symbol_demodulator_config& symbol_config)
  {
    configured_shape.reset();

    size_t nof_elements = static_cast<size_t>(symbol_config.nof_ports) * symbol_config.nof_subcarriers;

    cuda::cuda_expected<cuda::device_vector<cbf16_t>> extracted = cuda::device_vector<cbf16_t>::create(nof_elements);
    if (!extracted.has_value()) {
      log_once(extracted.error());
      return false;
    }
    cuda::cuda_expected<cuda::pinned_vector<cbf16_t>> staging = cuda::pinned_vector<cbf16_t>::create(nof_elements);
    if (!staging.has_value()) {
      log_once(staging.error());
      return false;
    }

    cuda::cuda_result configured = demodulator.configure(symbol_config, stream);
    if (!configured.has_value()) {
      log_once(configured.error());
      return false;
    }

    d_grid = std::move(extracted.value());
    h_grid = std::move(staging.value());
    windows.resize(symbol_config.nof_ports);
    configured_shape = symbol_config;

    return true;
  }

  /// Rebuilds the phase compensation table when the carrier moved.
  void update_phase_table()
  {
    double center_freq_Hz = next_center_freq_Hz.load(std::memory_order_relaxed);
    if (center_freq_Hz == config.center_freq_Hz) {
      return;
    }

    phase_table           = phase_compensation_lut(config.scs, config.cp, dft_size, center_freq_Hz, false);
    config.center_freq_Hz = center_freq_Hz;
  }

  /// Logs the first error the accelerator reports, so an OFDM symbol that keeps failing logs once.
  void log_once(const std::string& error)
  {
    if (!logged_error.exchange(true)) {
      logger.warning("The PUxCH demodulation on the GPU failed, the lower PHY demodulates on the CPU: {}", error);
    }
  }

  ocudulog::basic_logger&                             logger;
  puxch_baseband_demodulator_accelerator_config       config;
  unsigned                                            dft_size;
  unsigned                                            nof_symbols_per_slot;
  std::mutex                                          busy;
  cuda::cuda_stream                                   stream;
  cuda::ofdm_symbol_demodulator                       demodulator;
  cuda::cuda_event                                    copied;
  cuda::device_vector<cbf16_t>                        d_grid;
  cuda::pinned_vector<cbf16_t>                        h_grid;
  std::vector<span<const ci16_t>>                     windows;
  phase_compensation_lut                              phase_table;
  std::array<cf_t, 1>                                 phases = {};
  std::atomic<double>                                 next_center_freq_Hz;
  std::optional<cuda::ofdm_symbol_demodulator_config> configured_shape;
  std::atomic<bool>                                   logged_error{false};
};

} // namespace

bool ocudu::is_cuda_puxch_baseband_demodulator_accelerator_available()
{
  return cuda::is_ofdm_symbol_demodulator_available();
}

std::unique_ptr<puxch_baseband_demodulator_accelerator>
ocudu::create_cuda_puxch_baseband_demodulator_accelerator(const puxch_baseband_demodulator_accelerator_config& config)
{
  if (!cuda::is_ofdm_symbol_demodulator_available()) {
    return nullptr;
  }

  if (config.nof_ports > cuda::SYMBOL_DEMODULATOR_MAX_PORTS) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::cuda_stream> stream = cuda::cuda_stream::create();
  if (!stream.has_value()) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::ofdm_symbol_demodulator> demodulator = cuda::ofdm_symbol_demodulator::create();
  if (!demodulator.has_value()) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::cuda_event> copied = cuda::cuda_event::create();
  if (!copied.has_value()) {
    return nullptr;
  }

  return std::make_unique<puxch_baseband_demodulator_accelerator_cuda>(
      config, std::move(stream.value()), std::move(demodulator.value()), std::move(copied.value()));
}
