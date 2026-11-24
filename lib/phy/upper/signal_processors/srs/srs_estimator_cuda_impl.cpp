// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_estimator_cuda_impl.h"
#include "srs_validator_generic_impl.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/antenna_ports.h"
#include "ocudu/phy/support/resource_grid_reader.h"
#include "ocudu/phy/support/time_alignment_estimator/time_alignment_measurement.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_configuration.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_result.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/phy_time_unit.h"
#include "ocudu/ran/resource_block.h"
#include "ocudu/ran/srs/srs_channel_matrix.h"
#include "ocudu/ran/srs/srs_information.h"
#include "ocudu/support/math/math_utils.h"
#include "ocudu/support/ocudu_assert.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cuda_runtime.h>
#include <string>
#include <utility>

using namespace ocudu;

namespace {

/// Fills \c msg with the error of \c err and returns whether the validation succeeded.
[[maybe_unused]] bool handle_validation(std::string& msg, const error_type<std::string>& err)
{
  bool is_success = err.has_value();
  if (!is_success) {
    msg = err.error();
  }
  return is_success;
}

/// Returns true if an estimate of this size is worth running on the GPU.
bool is_workload_worth_accelerating(unsigned nof_rx_ports,
                                    unsigned nof_symbols,
                                    unsigned sequence_length,
                                    unsigned min_nof_pilot_re)
{
  if (min_nof_pilot_re == 0) {
    return true;
  }

  std::size_t nof_observed_pilots = static_cast<std::size_t>(nof_rx_ports) * nof_symbols * sequence_length;
  return nof_observed_pilots >= min_nof_pilot_re;
}

/// Returns the transform size that the time alignment of \c nof_required_re resource elements runs through.
unsigned get_ta_dft_size(unsigned nof_required_re)
{
  constexpr unsigned max_dft_size = pow2(log2_ceil(static_cast<unsigned>(MAX_NOF_SUBCARRIERS)));
  const unsigned     min_dft_size = pow2(log2_ceil(static_cast<unsigned>(
      1.0F / (15000 * phy_time_unit::from_timing_advance(1, subcarrier_spacing::kHz15).to_seconds()))));

  ocudu_assert(nof_required_re <= MAX_NOF_SUBCARRIERS,
               "The number of required RE (i.e., {}) is larger than the maximum allowed number of RE (i.e., {}).",
               nof_required_re,
               MAX_NOF_SUBCARRIERS);

  // Match the DFT size selection of time_alignment_estimator_dft_impl::get_idft().
  nof_required_re = (nof_required_re * max_dft_size) / MAX_NOF_SUBCARRIERS;
  return std::max(min_dft_size, pow2(log2_ceil(nof_required_re)));
}

/// Returns the largest time alignment, in samples, that the search may report.
unsigned get_ta_max_samples(unsigned correlation_size, unsigned stride, subcarrier_spacing scs, double max_ta)
{
  phy_time_unit half_cyclic_prefix_duration =
      phy_time_unit::from_units_of_kappa(144) / pow2(to_numerology_value(scs) + 1);
  double   sampling_rate_Hz = correlation_size * scs_to_khz(scs) * 1000 * stride;
  unsigned max_ta_samples   = std::floor(half_cyclic_prefix_duration.to_seconds() * sampling_rate_Hz);
  if (std::isnormal(max_ta)) {
    max_ta_samples = std::min(max_ta_samples, static_cast<unsigned>(std::floor(max_ta * sampling_rate_Hz)));
  }

  return max_ta_samples;
}

/// Returns the number of correlation lags that the time alignment is searched over.
unsigned
get_ta_correlation_window_size(unsigned correlation_size, unsigned stride, subcarrier_spacing scs, double max_ta)
{
  unsigned max_ta_samples = get_ta_max_samples(correlation_size, stride, scs, max_ta);

  // The search covers the early and the late window only. Two guard samples keep the fractional
  // peak fitting of the lags at the edges.
  return std::min(correlation_size / 2, max_ta_samples + 2U);
}

} // namespace

srs_estimator_cuda_impl::srs_estimator_cuda_impl(std::unique_ptr<low_papr_sequence_generator> sequence_generator_,
                                                 std::unique_ptr<srs_estimator>               fallback_,
                                                 unsigned                                     max_nof_prb_,
                                                 const cuda_srs_estimator_configuration&      config_,
                                                 std::shared_ptr<cuda::gpu_wait_quarantine>   quarantine_) :
  sequence_generator(std::move(sequence_generator_)),
  fallback(std::move(fallback_)),
  max_nof_prb(max_nof_prb_),
  config(config_),
  quarantine(quarantine_ ? std::move(quarantine_) : std::make_shared<cuda::gpu_wait_quarantine>())
{
  ocudu_assert(sequence_generator, "Invalid sequence generator.");
  ocudu_assert(fallback, "Invalid fallback SRS estimator.");
  ocudu_assert(max_nof_prb != 0, "Maximum number of PRB cannot be zero.");

  if (!is_srs_estimator_cuda_available()) {
    return;
  }
  if (::cudaSetDevice(config.device_id) != cudaSuccess) {
    static_cast<void>(::cudaGetLastError());
    return;
  }

  // A slot thread that waits for the GPU yields rather than spin, so that the driver threads that
  // report completion are able to run.
  cudaError_t scheduling = ::cudaSetDeviceFlags(cudaDeviceScheduleYield);
  if (scheduling == cudaErrorSetOnActiveProcess) {
    static_cast<void>(::cudaGetLastError());
  } else if (scheduling != cudaSuccess) {
    static_cast<void>(::cudaGetLastError());
    return;
  }

  cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
  if (!created_stream.has_value()) {
    return;
  }

  cuda::cuda_expected<cuda::srs_estimator_backend> created_backend = cuda::srs_estimator_backend::create();
  if (!created_backend.has_value()) {
    return;
  }

  // The blocks are reserved here rather than on a slot thread, for the largest grid that an
  // estimate of up to max_nof_prb resource blocks can arrive with.
  cuda::cuda_expected<cuda::resource_grid_device_stager> created_stager = cuda::resource_grid_device_stager::create(
      MAX_PORTS, get_nsymb_per_slot(cyclic_prefix::NORMAL), max_nof_prb * NOF_SUBCARRIERS_PER_RB);
  if (!created_stager.has_value()) {
    return;
  }

  stream        = std::move(created_stream.value());
  backend       = std::move(created_backend.value());
  stager        = std::move(created_stager.value());
  gpu_available = true;
}

srs_estimator_cuda_impl::~srs_estimator_cuda_impl()
{
  std::lock_guard<std::mutex> lock(estimator_mutex);
  if (gpu_available) {
    static_cast<void>(::cudaSetDevice(config.device_id));
  }
}

bool ocudu::is_srs_estimator_cuda_available()
{
  int nof_devices = 0;
  if ((::cudaGetDeviceCount(&nof_devices) != cudaSuccess) || (nof_devices == 0)) {
    static_cast<void>(::cudaGetLastError());
    return false;
  }

  return true;
}

srs_estimator_result srs_estimator_cuda_impl::estimate(const resource_grid_reader&        grid,
                                                       const srs_estimator_configuration& srs_config)
{
  std::lock_guard<std::mutex> lock(estimator_mutex);

  // The accelerated estimator accepts what the software estimator accepts.
  [[maybe_unused]] std::string msg;
  ocudu_assert(handle_validation(msg, srs_validator_generic_impl(max_nof_prb).is_valid(srs_config)), "{}", msg);

  if (!gpu_available) {
    return estimate_without_gpu(grid, srs_config, "the accelerated SRS estimator is not available");
  }
  if (::cudaSetDevice(config.device_id) != cudaSuccess) {
    static_cast<void>(::cudaGetLastError());
    return estimate_without_gpu(grid, srs_config, "the CUDA device could not be selected");
  }
  if (!is_gpu_usable()) {
    return estimate_without_gpu(grid, srs_config, "the GPU is out of use after a GPU wait gave up");
  }

  unsigned nof_rx_ports         = srs_config.ports.size();
  auto     nof_tx_ports         = static_cast<unsigned>(srs_config.resource.nof_antenna_ports);
  auto     nof_symbols          = static_cast<unsigned>(srs_config.resource.nof_symbols);
  unsigned nof_symbols_per_slot = get_nsymb_per_slot(cyclic_prefix::NORMAL);
  ocudu_assert(srs_config.resource.start_symbol.value() + nof_symbols <= nof_symbols_per_slot,
               "The start symbol index (i.e., {}) plus the number of symbols (i.e., {}) exceeds the number of symbols "
               "per slot (i.e., {})",
               srs_config.resource.start_symbol.value(),
               nof_symbols,
               nof_symbols_per_slot);

  subcarrier_spacing scs             = to_subcarrier_spacing(srs_config.slot.numerology());
  auto               comb_size       = static_cast<unsigned>(srs_config.resource.comb_size);
  srs_information    common_info     = get_srs_information(srs_config.resource, 0);
  unsigned           sequence_length = common_info.sequence_length;
  double             max_ta = 1.0 / static_cast<double>(common_info.n_cs_max * scs_to_khz(scs) * 1000 * comb_size);

  if ((sequence_length == 0) || (sequence_length > cuda::SRS_ESTIMATOR_MAX_SEQUENCE_LENGTH) ||
      (nof_rx_ports > cuda::SRS_ESTIMATOR_MAX_RX_PORTS) || (nof_tx_ports > cuda::SRS_ESTIMATOR_MAX_TX_PORTS)) {
    return estimate_without_gpu(grid, srs_config, "the sounding exceeds what the accelerated estimator covers");
  }

  unsigned dft_size = get_ta_dft_size(sequence_length);
  if (dft_size > cuda::SRS_ESTIMATOR_MAX_DFT_SIZE) {
    return estimate_without_gpu(grid, srs_config, "the time alignment transform exceeds what the backend covers");
  }

  // An estimate that is smaller than the copy of the grid is worth is left to the host.
  if (!config.force_gpu_path &&
      !is_workload_worth_accelerating(nof_rx_ports, nof_symbols, sequence_length, config.min_nof_pilot_re)) {
    return estimate_without_gpu(grid, srs_config, nullptr);
  }

  srs_information info_port0         = get_srs_information(srs_config.resource, /*i_antenna_port=*/0);
  bool            interleaved_pilots = (nof_tx_ports == 4) && (info_port0.n_cs >= info_port0.n_cs_max / 2);

  cuda::srs_estimator_geometry geometry = {};
  geometry.nof_rx_ports                 = nof_rx_ports;
  geometry.nof_tx_ports                 = nof_tx_ports;
  geometry.nof_symbols                  = nof_symbols;
  geometry.start_symbol                 = srs_config.resource.start_symbol.value();
  geometry.sequence_length              = sequence_length;
  geometry.comb_size                    = comb_size;
  geometry.grid_nof_ports               = grid.get_nof_ports();
  geometry.grid_nof_symbols             = grid.get_nof_symbols();
  geometry.grid_nof_subcarriers         = grid.get_nof_subc();
  geometry.scs_khz                      = scs_to_khz(scs);
  geometry.dft_size                     = dft_size;
  geometry.correlation_window_size =
      config.enable_windowed_correlation ? get_ta_correlation_window_size(dft_size, comb_size, scs, max_ta) : 0;
  geometry.ta_max_samples     = get_ta_max_samples(dft_size, comb_size, scs, max_ta);
  geometry.interleaved_pilots = interleaved_pilots;

  for (unsigned i_rx_port = 0; i_rx_port != nof_rx_ports; ++i_rx_port) {
    geometry.rx_ports[i_rx_port] = srs_config.ports[i_rx_port];
  }

  // The backend reserves its device memory for one sounding shape, so it is reconfigured only when
  // the shape of this estimate differs from the shape it holds.
  std::vector<int> shape = {static_cast<int>(geometry.nof_rx_ports),
                            static_cast<int>(geometry.nof_tx_ports),
                            static_cast<int>(geometry.nof_symbols),
                            static_cast<int>(geometry.start_symbol),
                            static_cast<int>(geometry.sequence_length),
                            static_cast<int>(geometry.comb_size),
                            static_cast<int>(geometry.grid_nof_ports),
                            static_cast<int>(geometry.grid_nof_symbols),
                            static_cast<int>(geometry.grid_nof_subcarriers),
                            static_cast<int>(geometry.scs_khz),
                            static_cast<int>(geometry.dft_size),
                            static_cast<int>(geometry.correlation_window_size),
                            static_cast<int>(geometry.ta_max_samples),
                            static_cast<int>(geometry.interleaved_pilots)};
  for (unsigned i_rx_port = 0; i_rx_port != nof_rx_ports; ++i_rx_port) {
    shape.push_back(static_cast<int>(geometry.rx_ports[i_rx_port]));
  }

  std::array<srs_information, cuda::SRS_ESTIMATOR_MAX_TX_PORTS> info_per_tx_port;
  for (unsigned i_tx_port = 0; i_tx_port != nof_tx_ports; ++i_tx_port) {
    srs_information info                   = get_srs_information(srs_config.resource, i_tx_port);
    info_per_tx_port[i_tx_port]            = info;
    geometry.initial_subcarrier[i_tx_port] = info.mapping_initial_subcarrier;
    shape.insert(shape.end(),
                 {static_cast<int>(info.sequence_length),
                  static_cast<int>(info.sequence_group),
                  static_cast<int>(info.sequence_number),
                  static_cast<int>(info.n_cs),
                  static_cast<int>(info.n_cs_max),
                  static_cast<int>(info.mapping_initial_subcarrier),
                  static_cast<int>(info.comb_size)});
  }

  if (shape != configured_shape) {
    sequences.resize(nof_tx_ports * sequence_length);
    for (unsigned i_tx_port = 0; i_tx_port != nof_tx_ports; ++i_tx_port) {
      srs_information info = info_per_tx_port[i_tx_port];

      static_vector<cf_t, cuda::SRS_ESTIMATOR_MAX_SEQUENCE_LENGTH> sequence(sequence_length);
      sequence_generator->generate(sequence, info.sequence_group, info.sequence_number, info.n_cs, info.n_cs_max);
      std::copy(sequence.begin(), sequence.end(), sequences.begin() + i_tx_port * sequence_length);
    }

    if (!backend.configure(geometry, span<const cf_t>(sequences), stream).has_value()) {
      configured_shape.clear();
      return estimate_without_gpu(grid, srs_config, "the accelerated estimator could not be configured");
    }
    configured_shape = std::move(shape);
  }

  // The copy of the grid and the estimation share this stream, so the copy of the next estimate
  // cannot overwrite the grid while this estimate still reads it.
  if (!stager.stage(grid, stream, config.gpu_wait_timeout).has_value()) {
    return estimate_without_gpu(grid, srs_config, "the grid could not be copied to the device");
  }

  cuda::srs_estimator_result                       gpu_result;
  cuda::cuda_expected<cuda::srs_estimator_outcome> outcome =
      backend.estimate(gpu_result, stager.get_grid().data(), config.gpu_wait_timeout, stream);

  if (!outcome.has_value()) {
    return estimate_without_gpu(grid, srs_config, "the accelerated estimate failed");
  }
  if (outcome.value() == cuda::srs_estimator_outcome::timed_out) {
    // The estimate stays queued and may still write the device memory of the backend, so the
    // estimator stays off the GPU until that work has finished.
    unsigned nof_timeouts = quarantine->on_wait_timeout(stream);
    if (cuda::is_gpu_failure_count_logged(nof_timeouts)) {
      ocudulog::fetch_basic_logger("PHY").error(
          "Accelerated SRS estimation: the GPU wait gave up, and the GPU stays unused until the work finishes ({} "
          "waits have given up so far)",
          nof_timeouts);
    }
    return estimate_without_gpu(grid, srs_config, "the GPU wait gave up");
  }

  srs_estimator_result result;
  result.time_alignment = time_alignment_measurement{.time_alignment = gpu_result.time_alignment.time_alignment_s,
                                                     .resolution     = gpu_result.time_alignment.resolution_s,
                                                     .min            = gpu_result.time_alignment.min_s,
                                                     .max            = gpu_result.time_alignment.max_s};
  result.channel_matrix = srs_channel_matrix(nof_rx_ports, nof_tx_ports);
  result.noise_variance = gpu_result.measurements.noise_variance;
  result.epre_dB        = gpu_result.measurements.epre_dB;
  result.rsrp_dB        = gpu_result.measurements.rsrp_dB;

  for (unsigned i_rx_port = 0; i_rx_port != nof_rx_ports; ++i_rx_port) {
    for (unsigned i_tx_port = 0; i_tx_port != nof_tx_ports; ++i_tx_port) {
      result.channel_matrix.set_coefficient(
          gpu_result.measurements.coefficients[i_rx_port * nof_tx_ports + i_tx_port], i_rx_port, i_tx_port);
    }
  }

  return result;
}

bool srs_estimator_cuda_impl::is_gpu_usable()
{
  cuda::gpu_wait_quarantine::state state = quarantine->poll();
  if (state == cuda::gpu_wait_quarantine::state::back_on_gpu) {
    ocudulog::fetch_basic_logger("PHY").warning(
        "Accelerated SRS estimation: the work that the GPU waits gave up on has finished, and the GPU is used again");
  }

  return state != cuda::gpu_wait_quarantine::state::off_gpu;
}

srs_estimator_result srs_estimator_cuda_impl::estimate_without_gpu(const resource_grid_reader&        grid,
                                                                   const srs_estimator_configuration& srs_config,
                                                                   const char*                        reason)
{
  if (!config.force_gpu_path) {
    ++nof_host_fallbacks;
    return fallback->estimate(grid, srs_config);
  }

  unsigned nof_drops = ++nof_dropped_estimates;
  if (cuda::is_gpu_failure_count_logged(nof_drops)) {
    ocudulog::fetch_basic_logger("PHY").error(
        "Accelerated SRS estimation failed on the forced GPU path ({}), and the estimate was dropped ({} estimates "
        "have been dropped so far)",
        (reason != nullptr) ? reason : "the GPU was passed over",
        nof_drops);
  }

  return {};
}
