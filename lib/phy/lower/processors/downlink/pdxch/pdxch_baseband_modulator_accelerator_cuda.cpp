// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../modulation/phase_compensation_lut.h"
#include "pdxch_baseband_modulator_accelerator.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/lower/processors/downlink/pdxch/pdxch_baseband_modulator.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ran/resource_block.h"
#include <array>
#include <atomic>

using namespace ocudu;

namespace {

/// \brief Modulates a slot of downlink channels on the GPU.
///
/// The modulator holds the device memory and the transform plan of the slot shape it was last
/// given, so a cell that keeps its shape allocates nothing after the first slot.
///
/// The resource grid is read from the host. The paths that read a grid the device owns arrive with
/// the resource grid device stager.
class pdxch_baseband_modulator_accelerator_cuda : public pdxch_baseband_modulator_accelerator
{
public:
  pdxch_baseband_modulator_accelerator_cuda(const pdxch_baseband_modulator_accelerator_config& config_,
                                            cuda::cuda_stream                                  stream_,
                                            cuda::pdxch_baseband_modulator                     modulator_) :
    logger(ocudulog::fetch_basic_logger("PHY")),
    config(config_),
    dft_size(config_.srate.get_dft_size(config_.scs)),
    nof_symbols_per_slot(get_nsymb_per_slot(config_.cp)),
    stream(std::move(stream_)),
    modulator(std::move(modulator_)),
    phase_table(config_.scs, config_.cp, dft_size, config_.center_freq_Hz, true),
    next_center_freq_Hz(config_.center_freq_Hz)
  {
  }

  // See interface for documentation.
  bool modulate(baseband_gateway_buffer_writer& buffer,
                const resource_grid_reader&     grid,
                unsigned                        i_symbol_sf_begin,
                span<const unsigned>            symbol_sizes) override
  {
    if ((buffer.get_nof_channels() != config.nof_ports) || (symbol_sizes.size() != nof_symbols_per_slot)) {
      return false;
    }

    span<ci16_t> samples = get_contiguous_samples(buffer);
    if (samples.empty()) {
      return false;
    }

    span<const cbf16_t> host_grid = get_host_grid(grid);
    if (host_grid.empty()) {
      return false;
    }

    update_phase_table();

    cuda::pdxch_baseband_modulator_config slot_config        = make_config(grid, i_symbol_sf_begin, symbol_sizes);
    span<const cf_t>                      phase_compensation = make_phase_compensation(i_symbol_sf_begin);
    if (!shape_is_configured(slot_config)) {
      cuda::cuda_result configured = modulator.configure(slot_config, stream);
      if (!configured.has_value()) {
        log_once(configured.error());
        configured_shape.reset();
        return false;
      }
      configured_shape = slot_config;
    }

    cuda::cuda_result queued = modulator.modulate(samples, host_grid, phase_compensation, stream);
    if (!queued.has_value()) {
      log_once(queued.error());
      return false;
    }

    cuda::cuda_result completed = modulator.wait(config.wait_timeout);
    if (!completed.has_value()) {
      log_once(completed.error());
      configured_shape.reset();
      return false;
    }

    return true;
  }

  // See interface for documentation.
  void set_center_frequency(double center_freq_Hz) override
  {
    next_center_freq_Hz.store(center_freq_Hz, std::memory_order_relaxed);
  }

private:
  /// Returns the samples of every antenna port as one block, or an empty span if the ports are not
  /// consecutive in memory.
  span<ci16_t> get_contiguous_samples(baseband_gateway_buffer_writer& buffer) const
  {
    span<ci16_t> first_port = buffer[0];
    if (first_port.empty()) {
      return {};
    }

    for (unsigned i_port = 1; i_port != config.nof_ports; ++i_port) {
      span<ci16_t> port_samples = buffer[i_port];
      if ((port_samples.data() != first_port.data() + static_cast<size_t>(i_port) * first_port.size()) ||
          (port_samples.size() != first_port.size())) {
        return {};
      }
    }

    return {first_port.data(), static_cast<size_t>(config.nof_ports) * first_port.size()};
  }

  /// Returns the resource grid as one block, or an empty span if the grid does not hold its
  /// resource elements in the order the modulation reads them.
  span<const cbf16_t> get_host_grid(const resource_grid_reader& grid) const
  {
    span<const cbf16_t> buffer = grid.get_buffer();
    span<const cbf16_t> first  = grid.get_view(0, 0);
    if (buffer.empty() || first.empty() || (buffer.data() != first.data())) {
      return {};
    }

    size_t nof_elements = static_cast<size_t>(config.nof_ports) * nof_symbols_per_slot * first.size();
    if (buffer.size() < nof_elements) {
      return {};
    }

    // The modulation reads the symbols of a port one after another, so a grid laid out otherwise is
    // one it cannot take.
    span<const cbf16_t> second = grid.get_view(0, 1);
    if (second.data() != first.data() + first.size()) {
      return {};
    }

    return buffer.first(nof_elements);
  }

  /// Builds the configuration of the slot the modulation covers.
  cuda::pdxch_baseband_modulator_config
  make_config(const resource_grid_reader& grid, unsigned i_symbol_sf_begin, span<const unsigned> symbol_sizes)
  {
    cuda::pdxch_baseband_modulator_config slot_config = {};
    slot_config.dft_size                              = dft_size;
    slot_config.nof_subcarriers                       = grid.get_view(0, 0).size();
    slot_config.nof_ports                             = config.nof_ports;
    slot_config.nof_symbols                           = nof_symbols_per_slot;
    slot_config.scale                                 = config.scale;

    unsigned sample_offset = 0;
    for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
      unsigned i_symbol_sf = i_symbol_sf_begin + i_symbol;

      slot_config.cyclic_prefix_lengths[i_symbol] =
          config.cp.get_length(i_symbol_sf, config.scs).to_samples(config.srate.to_Hz());
      slot_config.symbol_offsets[i_symbol] = sample_offset;

      sample_offset += symbol_sizes[i_symbol];
    }
    slot_config.nof_samples = sample_offset;

    return slot_config;
  }

  /// \brief Collects the phase compensation coefficient of every OFDM symbol of the slot.
  ///
  /// The coefficients rest on the position of the slot within the subframe, so they are given with
  /// the modulation rather than with the shape, which the slots of a subframe share.
  span<const cf_t> make_phase_compensation(unsigned i_symbol_sf_begin)
  {
    for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
      slot_phases[i_symbol] = phase_table.get_coefficient(i_symbol_sf_begin + i_symbol);
    }

    return span<const cf_t>(slot_phases.data(), nof_symbols_per_slot);
  }

  /// Returns true if the modulator already holds the shape of the slot.
  bool shape_is_configured(const cuda::pdxch_baseband_modulator_config& slot_config) const
  {
    if (!configured_shape.has_value()) {
      return false;
    }

    const cuda::pdxch_baseband_modulator_config& held = configured_shape.value();
    if ((held.dft_size != slot_config.dft_size) || (held.nof_subcarriers != slot_config.nof_subcarriers) ||
        (held.nof_ports != slot_config.nof_ports) || (held.nof_symbols != slot_config.nof_symbols) ||
        (held.nof_samples != slot_config.nof_samples) || (held.scale != slot_config.scale)) {
      return false;
    }

    for (unsigned i_symbol = 0; i_symbol != slot_config.nof_symbols; ++i_symbol) {
      if ((held.cyclic_prefix_lengths[i_symbol] != slot_config.cyclic_prefix_lengths[i_symbol]) ||
          (held.symbol_offsets[i_symbol] != slot_config.symbol_offsets[i_symbol])) {
        return false;
      }
    }

    return true;
  }

  /// Rebuilds the phase compensation table when the carrier moved.
  void update_phase_table()
  {
    double center_freq_Hz = next_center_freq_Hz.load(std::memory_order_relaxed);
    if (center_freq_Hz == config.center_freq_Hz) {
      return;
    }

    phase_table           = phase_compensation_lut(config.scs, config.cp, dft_size, center_freq_Hz, true);
    config.center_freq_Hz = center_freq_Hz;
  }

  /// Logs the first error the accelerator reports, so a slot that keeps failing logs once.
  void log_once(const std::string& error)
  {
    if (!logged_error.exchange(true)) {
      logger.warning("The PDxCH modulation on the GPU failed, the lower PHY modulates on the CPU: {}", error);
    }
  }

  ocudulog::basic_logger&                              logger;
  pdxch_baseband_modulator_accelerator_config          config;
  unsigned                                             dft_size;
  unsigned                                             nof_symbols_per_slot;
  cuda::cuda_stream                                    stream;
  cuda::pdxch_baseband_modulator                       modulator;
  phase_compensation_lut                               phase_table;
  std::array<cf_t, cuda::PDXCH_MODULATOR_MAX_SYMBOLS>  slot_phases = {};
  std::atomic<double>                                  next_center_freq_Hz;
  std::optional<cuda::pdxch_baseband_modulator_config> configured_shape;
  std::atomic<bool>                                    logged_error{false};
};

} // namespace

bool ocudu::is_cuda_pdxch_baseband_modulator_accelerator_available()
{
  return cuda::is_pdxch_baseband_modulator_available();
}

std::unique_ptr<pdxch_baseband_modulator_accelerator>
ocudu::create_cuda_pdxch_baseband_modulator_accelerator(const pdxch_baseband_modulator_accelerator_config& config)
{
  if (!cuda::is_pdxch_baseband_modulator_available()) {
    return nullptr;
  }

  if (config.nof_ports > cuda::PDXCH_MODULATOR_MAX_PORTS) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::cuda_stream> stream = cuda::cuda_stream::create();
  if (!stream.has_value()) {
    return nullptr;
  }

  cuda::cuda_expected<cuda::pdxch_baseband_modulator> modulator = cuda::pdxch_baseband_modulator::create();
  if (!modulator.has_value()) {
    return nullptr;
  }

  return std::make_unique<pdxch_baseband_modulator_accelerator_cuda>(
      config, std::move(stream.value()), std::move(modulator.value()));
}
