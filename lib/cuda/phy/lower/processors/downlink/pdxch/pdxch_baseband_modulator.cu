// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "vkFFT.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/adt/pinned_vector.h"
#include "ocudu/cuda/phy/lower/processors/downlink/pdxch/pdxch_baseband_modulator.h"
#include <algorithm>
#include <cstring>
#include <cuComplex.h>
#include <cuda.h>
#include <cuda_runtime.h>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Number of threads per block both modulation kernels are launched with.
constexpr int THREADS = 256;

/// \brief Slot shape as the post-processing kernel indexes it.
///
/// The public configuration uses unsigned values, while the kernel indexes with signed arithmetic,
/// so the values are converted once on the host.
struct postprocess_config {
  int    cyclic_prefix_lengths[PDXCH_MODULATOR_MAX_SYMBOLS];
  int    symbol_offsets[PDXCH_MODULATOR_MAX_SYMBOLS];
  float2 phases[PDXCH_MODULATOR_MAX_SYMBOLS];
  int    dft_size;
  int    nof_symbols;
  int    nof_samples;
  float  scale;
};

/// Widens a brain floating point value to single precision.
__device__ __forceinline__ float bf16_to_float(uint16_t value)
{
  return __uint_as_float(static_cast<unsigned>(value) << 16);
}

/// Widens a pair of brain floating point values to a single precision complex value.
__device__ __forceinline__ cuFloatComplex cbf16_to_complex(uint32_t packed)
{
  return make_cuFloatComplex(bf16_to_float(static_cast<uint16_t>(packed & 0xffffU)),
                             bf16_to_float(static_cast<uint16_t>(packed >> 16)));
}

/// Rounds a value to the nearest 16 bit integer, limiting it to the range the type holds.
__device__ __forceinline__ int16_t quantize(float value)
{
  value = fminf(fmaxf(value, -32768.0F), 32767.0F);
  return static_cast<int16_t>(lrintf(value));
}

/// \brief Maps the grid of one port and OFDM symbol onto the input of the inverse transform.
///
/// The grid holds the subcarriers in ascending order around the direct current subcarrier, while the
/// transform expects the negative frequencies at the end of its input, so the two halves of the grid
/// swap places. The subcarriers the grid does not reach are zero.
__global__ void map_grid_to_transform_kernel(cuFloatComplex* __restrict__ d_frequency,
                                             const uint32_t* __restrict__ d_grid,
                                             int dft_size,
                                             int nof_subcarriers,
                                             int nof_symbols,
                                             int nof_batches)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= nof_batches * dft_size) {
    return;
  }

  int subcarrier = index % dft_size;
  int batch      = index / dft_size;
  int port       = batch / nof_symbols;
  int symbol     = batch - port * nof_symbols;

  int half_grid       = nof_subcarriers / 2;
  int grid_subcarrier = -1;
  if (subcarrier >= dft_size - half_grid) {
    grid_subcarrier = subcarrier - (dft_size - half_grid);
  } else if (subcarrier < half_grid) {
    grid_subcarrier = subcarrier + half_grid;
  }

  cuFloatComplex value = make_cuFloatComplex(0.0F, 0.0F);
  if (grid_subcarrier >= 0) {
    value = cbf16_to_complex(d_grid[(port * nof_symbols + symbol) * nof_subcarriers + grid_subcarrier]);
  }
  d_frequency[batch * dft_size + subcarrier] = value;
}

/// \brief Assembles the baseband samples of one port and OFDM symbol.
///
/// The samples of the symbol follow its cyclic prefix, which repeats the end of the transform
/// output. Each sample is rotated by the phase compensation of its symbol, scaled and quantized.
__global__ void assemble_samples_kernel(int16_t* __restrict__ d_samples,
                                        const cuFloatComplex* __restrict__ d_time,
                                        postprocess_config config)
{
  int sample = blockIdx.x * blockDim.x + threadIdx.x;
  int batch  = blockIdx.y;
  int port   = batch / config.nof_symbols;
  int symbol = batch - port * config.nof_symbols;

  int symbol_offset = config.symbol_offsets[symbol];
  int next_offset   = (symbol + 1 < config.nof_symbols) ? config.symbol_offsets[symbol + 1] : config.nof_samples;
  int symbol_size   = next_offset - symbol_offset;
  if (sample >= symbol_size) {
    return;
  }

  int cyclic_prefix_length = config.cyclic_prefix_lengths[symbol];
  int source               = (sample < cyclic_prefix_length) ? (config.dft_size - cyclic_prefix_length + sample)
                                                             : (sample - cyclic_prefix_length);

  cuFloatComplex value = d_time[batch * config.dft_size + source];
  float2         phase = config.phases[symbol];

  float real = (value.x * phase.x - value.y * phase.y) * config.scale;
  float imag = (value.x * phase.y + value.y * phase.x) * config.scale;

  int destination            = (port * config.nof_samples + symbol_offset + sample) * 2;
  d_samples[destination]     = quantize(real * 32767.0F);
  d_samples[destination + 1] = quantize(imag * 32767.0F);
}

/// Returns a description of what makes the configuration unusable, or an empty string.
std::string validate(const pdxch_baseband_modulator_config& config)
{
  if ((config.dft_size == 0) || (config.nof_subcarriers == 0) || (config.nof_ports == 0) || (config.nof_symbols == 0) ||
      (config.nof_samples == 0)) {
    return "The modulation shape leaves one of its dimensions empty";
  }
  if (config.nof_ports > PDXCH_MODULATOR_MAX_PORTS) {
    return "The modulation covers more ports than the modulator supports";
  }
  if (config.nof_symbols > PDXCH_MODULATOR_MAX_SYMBOLS) {
    return "The modulation covers more OFDM symbols than the modulator supports";
  }
  if (config.nof_subcarriers > config.dft_size) {
    return "The grid holds more subcarriers than the inverse transform";
  }
  if ((config.nof_subcarriers % 2) != 0) {
    return "The grid holds an odd number of subcarriers";
  }
  if (config.symbol_offsets[0] != 0) {
    return "The first OFDM symbol starts after the first sample";
  }
  for (unsigned symbol = 0; symbol != config.nof_symbols; ++symbol) {
    if (config.cyclic_prefix_lengths[symbol] >= config.dft_size) {
      return "A cyclic prefix is as long as the inverse transform";
    }
    unsigned symbol_end = (symbol + 1 != config.nof_symbols) ? config.symbol_offsets[symbol + 1] : config.nof_samples;
    if ((symbol_end <= config.symbol_offsets[symbol]) || (symbol_end > config.nof_samples)) {
      return "The OFDM symbols do not partition the samples of a port";
    }
  }

  return {};
}

/// Converts the slot shape into the form the post-processing kernel indexes.
postprocess_config make_postprocess_config(const pdxch_baseband_modulator_config& config,
                                           span<const cf_t>                       phase_compensation)
{
  postprocess_config converted = {};
  for (unsigned symbol = 0; symbol != config.nof_symbols; ++symbol) {
    converted.cyclic_prefix_lengths[symbol] = static_cast<int>(config.cyclic_prefix_lengths[symbol]);
    converted.symbol_offsets[symbol]        = static_cast<int>(config.symbol_offsets[symbol]);
    converted.phases[symbol] = make_float2(phase_compensation[symbol].real(), phase_compensation[symbol].imag());
  }
  converted.dft_size    = static_cast<int>(config.dft_size);
  converted.nof_symbols = static_cast<int>(config.nof_symbols);
  converted.nof_samples = static_cast<int>(config.nof_samples);
  converted.scale       = config.scale;
  return converted;
}

} // namespace

/// \brief State of one modulator.
///
/// The blocks and the transform plan are sized for the configured slot shape and kept until the
/// shape changes, so that a steady stream of slots performs no allocation.
class pdxch_baseband_modulator::impl
{
public:
  ~impl() { release_plan(); }

  /// Takes ownership of the event the modulations are timed with.
  void set_done_event(cuda_event event) { done_event = std::move(event); }

  /// Returns true if a slot shape is configured.
  bool is_configured() const { return configured; }

  cuda_result configure(const pdxch_baseband_modulator_config& new_config, const cuda_stream& stream);

  cuda_result modulate(span<ci16_t>        samples,
                       span<const cbf16_t> grid,
                       span<const cf_t>    phase_compensation,
                       const cuda_stream&  stream);

  cuda_result wait(std::chrono::microseconds timeout);

private:
  /// Builds the inverse transform plan for the configured shape.
  cuda_result build_plan(const cuda_stream& stream);

  /// Releases the inverse transform plan.
  void release_plan()
  {
    if (vkfft_valid) {
      deleteVkFFT(&vkfft_app);
      std::memset(&vkfft_app, 0, sizeof(vkfft_app));
      vkfft_valid = false;
    }
  }

  /// Slot shape the blocks and the plan are sized for.
  pdxch_baseband_modulator_config config = {};
  /// A slot shape is configured.
  bool configured = false;
  /// Input and output of the inverse transform, one batch per port and OFDM symbol.
  device_vector<cuFloatComplex> d_frequency;
  /// Grid the modulation reads.
  device_vector<uint32_t> d_grid;
  /// Samples the modulation writes.
  device_vector<ci16_t> d_samples;
  /// Page-locked block the grid is staged through.
  pinned_vector<uint32_t> h_grid;
  /// Page-locked block the samples are staged through.
  pinned_vector<ci16_t> h_samples;
  /// Block the samples of the queued modulation are copied to once it completes.
  span<ci16_t> pending_samples;
  /// Completion of the queued modulation.
  cuda_event done_event;
  /// Inverse transform plan.
  VkFFTApplication vkfft_app = {};
  /// Device the plan is built for.
  CUdevice vkfft_device = 0;
  /// Stream the plan is built for.
  ::cudaStream_t vkfft_stream = nullptr;
  /// Block the plan transforms in place.
  void* vkfft_buffer = nullptr;
  /// Length of the block the plan transforms, in bytes.
  pfUINT vkfft_buffer_size = 0;
  /// The plan is built.
  bool vkfft_valid = false;
};

cuda_result pdxch_baseband_modulator::impl::build_plan(const cuda_stream& stream)
{
  auto native = static_cast<::cudaStream_t>(stream.native());
  if (vkfft_valid && (vkfft_stream == native) && (vkfft_buffer == d_frequency.data())) {
    return {};
  }

  release_plan();

  int         device = 0;
  cuda_result result = check_cuda_error(::cudaGetDevice(&device), "query the current CUDA device");
  if (!result.has_value()) {
    return result;
  }
  if (cuDeviceGet(&vkfft_device, device) != CUDA_SUCCESS) {
    return make_unexpected(std::string("Failed to obtain the CUDA driver handle of the device"));
  }

  vkfft_stream      = native;
  vkfft_buffer      = d_frequency.data();
  vkfft_buffer_size = static_cast<pfUINT>(d_frequency.size_bytes());

  VkFFTConfiguration configuration     = {};
  configuration.FFTdim                 = 1;
  configuration.size[0]                = static_cast<pfUINT>(config.dft_size);
  configuration.device                 = &vkfft_device;
  configuration.stream                 = &vkfft_stream;
  configuration.num_streams            = 1;
  configuration.numberBatches          = static_cast<pfUINT>(config.nof_ports) * config.nof_symbols;
  configuration.bufferSize             = &vkfft_buffer_size;
  configuration.buffer                 = &vkfft_buffer;
  configuration.makeInversePlanOnly    = 1;
  configuration.normalize              = 0;
  configuration.disableReorderFourStep = 1;
  configuration.useLUT                 = 1;
  configuration.aimThreads             = 128;

  if (initializeVkFFT(&vkfft_app, configuration) != VKFFT_SUCCESS) {
    std::memset(&vkfft_app, 0, sizeof(vkfft_app));
    return make_unexpected(std::string("Failed to build the PDxCH inverse transform plan"));
  }
  vkfft_valid = true;

  return {};
}

cuda_result pdxch_baseband_modulator::impl::configure(const pdxch_baseband_modulator_config& new_config,
                                                      const cuda_stream&                     stream)
{
  std::string invalid = validate(new_config);
  if (!invalid.empty()) {
    return make_unexpected(invalid);
  }

  configured = false;
  config     = new_config;

  size_t nof_batches  = static_cast<size_t>(config.nof_ports) * config.nof_symbols;
  size_t nof_elements = nof_batches * config.dft_size;
  size_t nof_grid     = nof_batches * config.nof_subcarriers;
  size_t nof_samples  = static_cast<size_t>(config.nof_ports) * config.nof_samples;

  cuda_expected<device_vector<cuFloatComplex>> frequency = device_vector<cuFloatComplex>::create(nof_elements);
  if (!frequency.has_value()) {
    return make_unexpected(frequency.error());
  }
  cuda_expected<device_vector<uint32_t>> grid = device_vector<uint32_t>::create(nof_grid);
  if (!grid.has_value()) {
    return make_unexpected(grid.error());
  }
  cuda_expected<device_vector<ci16_t>> samples = device_vector<ci16_t>::create(nof_samples);
  if (!samples.has_value()) {
    return make_unexpected(samples.error());
  }
  cuda_expected<pinned_vector<uint32_t>> grid_staging = pinned_vector<uint32_t>::create(nof_grid);
  if (!grid_staging.has_value()) {
    return make_unexpected(grid_staging.error());
  }
  cuda_expected<pinned_vector<ci16_t>> sample_staging = pinned_vector<ci16_t>::create(nof_samples);
  if (!sample_staging.has_value()) {
    return make_unexpected(sample_staging.error());
  }

  // The plan is built for the block it transforms, so the blocks are taken before the plan.
  d_frequency = std::move(frequency.value());
  d_grid      = std::move(grid.value());
  d_samples   = std::move(samples.value());
  h_grid      = std::move(grid_staging.value());
  h_samples   = std::move(sample_staging.value());

  // A modulation the caller gave up on may still write its staging block, so the block it would be
  // copied to is forgotten with the shape.
  pending_samples = {};

  cuda_result result = build_plan(stream);
  if (!result.has_value()) {
    return result;
  }

  configured = true;

  return {};
}

cuda_result pdxch_baseband_modulator::impl::modulate(span<ci16_t>        samples,
                                                     span<const cbf16_t> grid,
                                                     span<const cf_t>    phase_compensation,
                                                     const cuda_stream&  stream)
{
  if (!configured) {
    return make_unexpected(std::string("The modulator holds no slot shape"));
  }
  if (samples.size() != static_cast<size_t>(config.nof_ports) * config.nof_samples) {
    return make_unexpected(std::string("The block of modulated samples does not match the slot shape"));
  }
  if (grid.size() != h_grid.size()) {
    return make_unexpected(std::string("The grid does not match the slot shape"));
  }
  if (phase_compensation.size() != config.nof_symbols) {
    return make_unexpected(std::string("The phase compensation does not cover the OFDM symbols of the slot"));
  }
  // A copy queued from pageable memory blocks the calling thread for a time the caller cannot bound,
  // so the grid reaches the device through the page-locked block.
  std::memcpy(h_grid.data(), grid.data(), grid.size() * sizeof(cbf16_t));
  cuda_result result = copy_to_device_async(d_grid, span<const uint32_t>(h_grid.data(), h_grid.size()), stream);
  if (!result.has_value()) {
    return result;
  }

  int nof_batches = static_cast<int>(config.nof_ports * config.nof_symbols);
  int nof_blocks  = (nof_batches * static_cast<int>(config.dft_size) + THREADS - 1) / THREADS;
  map_grid_to_transform_kernel<<<nof_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      d_frequency.data(),
      d_grid.data(),
      static_cast<int>(config.dft_size),
      static_cast<int>(config.nof_subcarriers),
      static_cast<int>(config.nof_symbols),
      nof_batches);
  result = check_last_cuda_error("launch the PDxCH grid mapping kernel");
  if (!result.has_value()) {
    return result;
  }

  VkFFTLaunchParams launch_params = {};
  launch_params.buffer            = &vkfft_buffer;
  if (VkFFTAppend(&vkfft_app, 1, &launch_params) != VKFFT_SUCCESS) {
    return make_unexpected(std::string("Failed to enqueue the PDxCH inverse transform"));
  }

  unsigned longest_symbol = 0;
  for (unsigned symbol = 0; symbol != config.nof_symbols; ++symbol) {
    unsigned symbol_end = (symbol + 1 != config.nof_symbols) ? config.symbol_offsets[symbol + 1] : config.nof_samples;
    longest_symbol      = std::max(longest_symbol, symbol_end - config.symbol_offsets[symbol]);
  }

  dim3 assemble_blocks((longest_symbol + THREADS - 1) / THREADS, nof_batches);
  // The kernel writes the real and the imaginary part of a sample separately.
  assemble_samples_kernel<<<assemble_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      reinterpret_cast<int16_t*>(d_samples.data()),
      d_frequency.data(),
      make_postprocess_config(config, phase_compensation));
  result = check_last_cuda_error("launch the PDxCH sample assembly kernel");
  if (!result.has_value()) {
    return result;
  }

  result = copy_to_host_async(span<ci16_t>(h_samples.data(), h_samples.size()), d_samples, stream);
  if (!result.has_value()) {
    return result;
  }

  result = done_event.record(stream);
  if (!result.has_value()) {
    return result;
  }

  pending_samples = samples;

  return {};
}

cuda_result pdxch_baseband_modulator::impl::wait(std::chrono::microseconds timeout)
{
  cuda_result result = done_event.wait_for(timeout);

  // A modulation the caller gave up on may still write the staging block, so the samples are copied
  // out only once the device is known to have finished with it.
  span<ci16_t> samples = pending_samples;
  pending_samples      = {};
  if (!result.has_value()) {
    return result;
  }
  if (samples.empty()) {
    return {};
  }

  std::memcpy(samples.data(), h_samples.data(), samples.size() * sizeof(ci16_t));

  return {};
}

cuda_expected<pdxch_baseband_modulator> pdxch_baseband_modulator::create()
{
  if (!is_pdxch_baseband_modulator_available()) {
    return make_unexpected(std::string("No CUDA device is available for the PDxCH modulator"));
  }

  auto pimpl = std::make_unique<impl>();

  cuda_expected<cuda_event> done = cuda_event::create();
  if (!done.has_value()) {
    return make_unexpected(done.error());
  }
  pimpl->set_done_event(std::move(done.value()));

  return pdxch_baseband_modulator(std::move(pimpl));
}

pdxch_baseband_modulator::pdxch_baseband_modulator() = default;

pdxch_baseband_modulator::pdxch_baseband_modulator(std::unique_ptr<impl> impl_) : pimpl(std::move(impl_)) {}

pdxch_baseband_modulator::~pdxch_baseband_modulator() = default;

pdxch_baseband_modulator::pdxch_baseband_modulator(pdxch_baseband_modulator&& other) noexcept = default;

pdxch_baseband_modulator& pdxch_baseband_modulator::operator=(pdxch_baseband_modulator&& other) noexcept = default;

bool pdxch_baseband_modulator::is_valid() const
{
  return (pimpl != nullptr) && pimpl->is_configured();
}

cuda_result pdxch_baseband_modulator::configure(const pdxch_baseband_modulator_config& config,
                                                const cuda_stream&                     stream)
{
  return pimpl->configure(config, stream);
}

cuda_result pdxch_baseband_modulator::modulate(span<ci16_t>        samples,
                                               span<const cbf16_t> grid,
                                               span<const cf_t>    phase_compensation,
                                               const cuda_stream&  stream)
{
  return pimpl->modulate(samples, grid, phase_compensation, stream);
}

cuda_result pdxch_baseband_modulator::wait(std::chrono::microseconds timeout)
{
  return pimpl->wait(timeout);
}

bool ocudu::cuda::is_pdxch_baseband_modulator_available()
{
  int nof_devices = 0;
  if ((::cudaGetDeviceCount(&nof_devices) != cudaSuccess) || (nof_devices == 0)) {
    // The query leaves the error latched on the context, which would surface at an unrelated call.
    (void)::cudaGetLastError();
    return false;
  }
  return true;
}
