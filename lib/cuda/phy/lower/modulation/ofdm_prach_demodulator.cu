// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "vkFFT.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/adt/pinned_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_prach_demodulator.h"
#include <cstring>
#include <cuComplex.h>
#include <cuda.h>
#include <cuda_runtime.h>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Number of threads per block the demodulation kernels are launched with.
constexpr int THREADS = 256;

/// \brief Occasion shape as the extraction kernel indexes it.
///
/// The public configuration uses unsigned values, while the kernel indexes with signed arithmetic,
/// so the values are converted once on the host.
struct extract_config {
  int   initial_subcarrier[PRACH_DEMODULATOR_MAX_FD_OCCASIONS];
  int   dft_size;
  int   sequence_length;
  int   nof_symbols;
  int   nof_fd_occasions;
  int   prach_grid_size;
  int   symbol_stride;
  int   fd_occasion_stride;
  float dft_scale;
};

/// Narrows a single precision value to brain floating point, rounding to nearest even.
__device__ __forceinline__ uint16_t float_to_bf16(float value)
{
  uint32_t bits = __float_as_uint(value);
  bits += 0x7fffU + ((bits >> 16) & 1U);
  return static_cast<uint16_t>(bits >> 16);
}

/// Narrows a single precision complex value to a pair of brain floating point values.
__device__ __forceinline__ uint32_t complex_to_cbf16(cuFloatComplex value)
{
  return static_cast<uint32_t>(float_to_bf16(value.x)) | (static_cast<uint32_t>(float_to_bf16(value.y)) << 16);
}

/// Gathers the samples each OFDM symbol transforms, leaving the cyclic prefix behind.
__global__ void load_samples_kernel(cuFloatComplex* __restrict__ d_frequency,
                                    const cuFloatComplex* __restrict__ d_input,
                                    int dft_size,
                                    int nof_symbols,
                                    int cyclic_prefix_length)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= dft_size * nof_symbols) {
    return;
  }

  int sample         = index % dft_size;
  int symbol         = index / dft_size;
  d_frequency[index] = d_input[cyclic_prefix_length + symbol * dft_size + sample];
}

/// Gathers the samples each OFDM symbol transforms, widening them to single precision.
__global__ void load_samples_ci16_kernel(cuFloatComplex* __restrict__ d_frequency,
                                         const int16_t* __restrict__ d_input,
                                         int   dft_size,
                                         int   nof_symbols,
                                         int   cyclic_prefix_length,
                                         float input_scale)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= dft_size * nof_symbols) {
    return;
  }

  int sample         = index % dft_size;
  int symbol         = index / dft_size;
  int source         = cyclic_prefix_length + symbol * dft_size + sample;
  d_frequency[index] = make_cuFloatComplex(static_cast<float>(d_input[2 * source]) * input_scale,
                                           static_cast<float>(d_input[2 * source + 1]) * input_scale);
}

/// \brief Gathers the subcarriers of every frequency domain occasion into the PRACH grid.
///
/// The transform leaves the negative frequencies at the end of its output, while an occasion counts
/// its subcarriers from the lowest frequency of the PRACH grid, so the two halves swap places.
__global__ void extract_occasions_kernel(uint32_t* __restrict__ d_grid,
                                         const cuFloatComplex* __restrict__ d_frequency,
                                         extract_config config)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= config.nof_fd_occasions * config.nof_symbols * config.sequence_length) {
    return;
  }

  int subcarrier  = index % config.sequence_length;
  int occasion    = index / config.sequence_length;
  int symbol      = occasion % config.nof_symbols;
  int fd_occasion = occasion / config.nof_symbols;

  int half_grid       = config.prach_grid_size / 2;
  int grid_subcarrier = config.initial_subcarrier[fd_occasion] + subcarrier;
  int source =
      (grid_subcarrier < half_grid) ? (config.dft_size - half_grid + grid_subcarrier) : (grid_subcarrier - half_grid);

  cuFloatComplex value = d_frequency[symbol * config.dft_size + source];
  value.x *= config.dft_scale;
  value.y *= config.dft_scale;

  d_grid[fd_occasion * config.fd_occasion_stride + symbol * config.symbol_stride + subcarrier] =
      complex_to_cbf16(value);
}

/// Returns a description of what makes the configuration unusable, or an empty string.
std::string validate(const ofdm_prach_demodulator_config& config)
{
  if ((config.dft_size == 0) || (config.sequence_length == 0) || (config.nof_symbols == 0) ||
      (config.nof_fd_occasions == 0) || (config.input_nof_samples == 0) || (config.prach_grid_size == 0)) {
    return "The demodulation shape leaves one of its dimensions empty";
  }
  if (config.nof_fd_occasions > PRACH_DEMODULATOR_MAX_FD_OCCASIONS) {
    return "The demodulation covers more frequency domain occasions than the demodulator supports";
  }
  if (config.input_nof_samples < config.cyclic_prefix_length + config.nof_symbols * config.dft_size) {
    return "The occasion holds fewer samples than its cyclic prefix and OFDM symbols require";
  }
  if (config.prach_grid_size > config.dft_size) {
    return "The PRACH grid holds more subcarriers than the transform";
  }
  for (unsigned occasion = 0; occasion != config.nof_fd_occasions; ++occasion) {
    if (config.initial_subcarrier[occasion] + config.sequence_length > config.prach_grid_size) {
      return "A frequency domain occasion reaches past the PRACH grid";
    }
  }

  return {};
}

/// Converts the occasion shape into the form the extraction kernel indexes.
extract_config make_extract_config(const ofdm_prach_demodulator_config& config)
{
  extract_config converted = {};
  for (unsigned occasion = 0; occasion != config.nof_fd_occasions; ++occasion) {
    converted.initial_subcarrier[occasion] = static_cast<int>(config.initial_subcarrier[occasion]);
  }
  converted.dft_size           = static_cast<int>(config.dft_size);
  converted.sequence_length    = static_cast<int>(config.sequence_length);
  converted.nof_symbols        = static_cast<int>(config.nof_symbols);
  converted.nof_fd_occasions   = static_cast<int>(config.nof_fd_occasions);
  converted.prach_grid_size    = static_cast<int>(config.prach_grid_size);
  converted.symbol_stride      = static_cast<int>(config.symbol_stride);
  converted.fd_occasion_stride = static_cast<int>(config.fd_occasion_stride);
  converted.dft_scale          = config.dft_scale;
  return converted;
}

} // namespace

/// \brief State of one demodulator.
///
/// The blocks and the transform plan are sized for the configured occasion shape and kept until the
/// shape changes, so that a steady stream of occasions performs no allocation.
class ofdm_prach_demodulator::impl
{
public:
  ~impl() { release_plan(); }

  /// Takes ownership of the event the demodulations are timed with.
  void set_done_event(cuda_event event) { done_event = std::move(event); }

  /// Returns true if an occasion shape is configured.
  bool is_configured() const { return configured; }

  cuda_result configure(const ofdm_prach_demodulator_config& new_config, const cuda_stream& stream);

  cuda_result demodulate(span<cbf16_t> grid, span<const cf_t> input, const cuda_stream& stream);

  cuda_result demodulate(span<cbf16_t> grid, span<const ci16_t> input, float input_scale, const cuda_stream& stream);

  cuda_result wait(std::chrono::microseconds timeout) const { return done_event.wait_for(timeout); }

private:
  /// Builds the transform plan for the configured shape.
  cuda_result build_plan(const cuda_stream& stream);

  /// Releases the transform plan.
  void release_plan()
  {
    if (vkfft_valid) {
      deleteVkFFT(&vkfft_app);
      std::memset(&vkfft_app, 0, sizeof(vkfft_app));
      vkfft_valid = false;
    }
  }

  /// Returns a description of what makes the grid unusable, or an empty string.
  std::string validate_grid(span<const cbf16_t> grid) const;

  /// Queues the transform and the extraction of the samples held in the frequency block.
  cuda_result enqueue_demodulation(span<cbf16_t> grid, const cuda_stream& stream);

  /// Occasion shape the blocks and the plan are sized for.
  ofdm_prach_demodulator_config config = {};
  /// An occasion shape is configured.
  bool configured = false;
  /// Samples the demodulation reads.
  device_vector<cf_t> d_input;
  /// Samples the demodulation reads, as pairs of 16 bit integers.
  device_vector<ci16_t> d_input_ci16;
  /// Input and output of the transform, one batch per OFDM symbol.
  device_vector<cuFloatComplex> d_frequency;
  /// Page-locked block the samples are staged through.
  pinned_vector<cf_t> h_input;
  /// Page-locked block the samples held as 16 bit integers are staged through.
  pinned_vector<ci16_t> h_input_ci16;
  /// Completion of the queued demodulation.
  cuda_event done_event;
  /// Transform plan.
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

cuda_result ofdm_prach_demodulator::impl::build_plan(const cuda_stream& stream)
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

  VkFFTConfiguration configuration  = {};
  configuration.FFTdim              = 1;
  configuration.size[0]             = static_cast<pfUINT>(config.dft_size);
  configuration.device              = &vkfft_device;
  configuration.stream              = &vkfft_stream;
  configuration.num_streams         = 1;
  configuration.numberBatches       = static_cast<pfUINT>(config.nof_symbols);
  configuration.bufferSize          = &vkfft_buffer_size;
  configuration.buffer              = &vkfft_buffer;
  configuration.makeForwardPlanOnly = 1;
  configuration.normalize           = 0;
  configuration.useLUT              = 1;
  configuration.aimThreads          = 128;

  if (initializeVkFFT(&vkfft_app, configuration) != VKFFT_SUCCESS) {
    std::memset(&vkfft_app, 0, sizeof(vkfft_app));
    return make_unexpected(std::string("Failed to build the PRACH transform plan"));
  }
  vkfft_valid = true;

  return {};
}

cuda_result ofdm_prach_demodulator::impl::configure(const ofdm_prach_demodulator_config& new_config,
                                                    const cuda_stream&                   stream)
{
  std::string invalid = validate(new_config);
  if (!invalid.empty()) {
    return make_unexpected(invalid);
  }

  configured = false;
  config     = new_config;

  size_t nof_frequency = static_cast<size_t>(config.nof_symbols) * config.dft_size;

  cuda_expected<device_vector<cf_t>> input = device_vector<cf_t>::create(config.input_nof_samples);
  if (!input.has_value()) {
    return make_unexpected(input.error());
  }
  cuda_expected<device_vector<ci16_t>> input_ci16 = device_vector<ci16_t>::create(config.input_nof_samples);
  if (!input_ci16.has_value()) {
    return make_unexpected(input_ci16.error());
  }
  cuda_expected<device_vector<cuFloatComplex>> frequency = device_vector<cuFloatComplex>::create(nof_frequency);
  if (!frequency.has_value()) {
    return make_unexpected(frequency.error());
  }
  cuda_expected<pinned_vector<cf_t>> staging = pinned_vector<cf_t>::create(config.input_nof_samples);
  if (!staging.has_value()) {
    return make_unexpected(staging.error());
  }
  cuda_expected<pinned_vector<ci16_t>> staging_ci16 = pinned_vector<ci16_t>::create(config.input_nof_samples);
  if (!staging_ci16.has_value()) {
    return make_unexpected(staging_ci16.error());
  }

  // The plan is built for the block it transforms, so the blocks are taken before the plan.
  d_input      = std::move(input.value());
  d_input_ci16 = std::move(input_ci16.value());
  d_frequency  = std::move(frequency.value());
  h_input      = std::move(staging.value());
  h_input_ci16 = std::move(staging_ci16.value());

  cuda_result result = build_plan(stream);
  if (!result.has_value()) {
    return result;
  }

  configured = true;

  return {};
}

std::string ofdm_prach_demodulator::impl::validate_grid(span<const cbf16_t> grid) const
{
  if (!configured) {
    return "The demodulator holds no occasion shape";
  }

  size_t required = static_cast<size_t>(config.nof_fd_occasions - 1) * config.fd_occasion_stride +
                    static_cast<size_t>(config.nof_symbols - 1) * config.symbol_stride + config.sequence_length;
  if (grid.size() < required) {
    return "The PRACH grid is smaller than the occasion shape requires";
  }

  return {};
}

cuda_result ofdm_prach_demodulator::impl::enqueue_demodulation(span<cbf16_t> grid, const cuda_stream& stream)
{
  VkFFTLaunchParams launch_params = {};
  launch_params.buffer            = &vkfft_buffer;
  if (VkFFTAppend(&vkfft_app, -1, &launch_params) != VKFFT_SUCCESS) {
    return make_unexpected(std::string("Failed to enqueue the PRACH transform"));
  }

  int nof_subcarriers = static_cast<int>(config.nof_fd_occasions * config.nof_symbols * config.sequence_length);
  int nof_blocks      = (nof_subcarriers + THREADS - 1) / THREADS;
  // The kernel writes a pair of brain floating point values as one word.
  extract_occasions_kernel<<<nof_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      reinterpret_cast<uint32_t*>(grid.data()), d_frequency.data(), make_extract_config(config));
  cuda_result result = check_last_cuda_error("launch the PRACH extraction kernel");
  if (!result.has_value()) {
    return result;
  }

  return done_event.record(stream);
}

cuda_result
ofdm_prach_demodulator::impl::demodulate(span<cbf16_t> grid, span<const cf_t> input, const cuda_stream& stream)
{
  std::string invalid = validate_grid(grid);
  if (!invalid.empty()) {
    return make_unexpected(invalid);
  }
  if (input.size() < config.input_nof_samples) {
    return make_unexpected(std::string("The occasion holds fewer samples than its shape requires"));
  }

  // A copy queued from pageable memory blocks the calling thread for a time the caller cannot bound,
  // so the samples reach the device through the page-locked block.
  std::memcpy(h_input.data(), input.data(), h_input.size_bytes());
  cuda_result result = copy_to_device_async(d_input, span<const cf_t>(h_input.data(), h_input.size()), stream);
  if (!result.has_value()) {
    return result;
  }

  int nof_blocks = (static_cast<int>(d_frequency.size()) + THREADS - 1) / THREADS;
  load_samples_kernel<<<nof_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      d_frequency.data(),
      reinterpret_cast<const cuFloatComplex*>(d_input.data()),
      static_cast<int>(config.dft_size),
      static_cast<int>(config.nof_symbols),
      static_cast<int>(config.cyclic_prefix_length));
  result = check_last_cuda_error("launch the PRACH sample loading kernel");
  if (!result.has_value()) {
    return result;
  }

  return enqueue_demodulation(grid, stream);
}

cuda_result ofdm_prach_demodulator::impl::demodulate(span<cbf16_t>      grid,
                                                     span<const ci16_t> input,
                                                     float              input_scale,
                                                     const cuda_stream& stream)
{
  std::string invalid = validate_grid(grid);
  if (!invalid.empty()) {
    return make_unexpected(invalid);
  }
  if (input.size() < config.input_nof_samples) {
    return make_unexpected(std::string("The occasion holds fewer samples than its shape requires"));
  }

  std::memcpy(h_input_ci16.data(), input.data(), h_input_ci16.size_bytes());
  cuda_result result =
      copy_to_device_async(d_input_ci16, span<const ci16_t>(h_input_ci16.data(), h_input_ci16.size()), stream);
  if (!result.has_value()) {
    return result;
  }

  int nof_blocks = (static_cast<int>(d_frequency.size()) + THREADS - 1) / THREADS;
  // The kernel reads the real and the imaginary part of a sample separately.
  load_samples_ci16_kernel<<<nof_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      d_frequency.data(),
      reinterpret_cast<const int16_t*>(d_input_ci16.data()),
      static_cast<int>(config.dft_size),
      static_cast<int>(config.nof_symbols),
      static_cast<int>(config.cyclic_prefix_length),
      input_scale);
  result = check_last_cuda_error("launch the PRACH sample loading kernel");
  if (!result.has_value()) {
    return result;
  }

  return enqueue_demodulation(grid, stream);
}

cuda_expected<ofdm_prach_demodulator> ofdm_prach_demodulator::create()
{
  if (!is_ofdm_prach_demodulator_available()) {
    return make_unexpected(std::string("No CUDA device is available for the PRACH demodulator"));
  }

  auto pimpl = std::make_unique<impl>();

  cuda_expected<cuda_event> done = cuda_event::create();
  if (!done.has_value()) {
    return make_unexpected(done.error());
  }
  pimpl->set_done_event(std::move(done.value()));

  return ofdm_prach_demodulator(std::move(pimpl));
}

ofdm_prach_demodulator::ofdm_prach_demodulator() = default;

ofdm_prach_demodulator::ofdm_prach_demodulator(std::unique_ptr<impl> impl_) : pimpl(std::move(impl_)) {}

ofdm_prach_demodulator::~ofdm_prach_demodulator() = default;

ofdm_prach_demodulator::ofdm_prach_demodulator(ofdm_prach_demodulator&& other) noexcept = default;

ofdm_prach_demodulator& ofdm_prach_demodulator::operator=(ofdm_prach_demodulator&& other) noexcept = default;

bool ofdm_prach_demodulator::is_valid() const
{
  return (pimpl != nullptr) && pimpl->is_configured();
}

cuda_result ofdm_prach_demodulator::configure(const ofdm_prach_demodulator_config& config, const cuda_stream& stream)
{
  return pimpl->configure(config, stream);
}

cuda_result ofdm_prach_demodulator::demodulate(span<cbf16_t> grid, span<const cf_t> input, const cuda_stream& stream)
{
  return pimpl->demodulate(grid, input, stream);
}

cuda_result ofdm_prach_demodulator::demodulate(span<cbf16_t>      grid,
                                               span<const ci16_t> input,
                                               float              input_scale,
                                               const cuda_stream& stream)
{
  return pimpl->demodulate(grid, input, input_scale, stream);
}

cuda_result ofdm_prach_demodulator::wait(std::chrono::microseconds timeout) const
{
  return pimpl->wait(timeout);
}

bool ocudu::cuda::is_ofdm_prach_demodulator_available()
{
  int nof_devices = 0;
  if ((::cudaGetDeviceCount(&nof_devices) != cudaSuccess) || (nof_devices == 0)) {
    // The query leaves the error latched on the context, which would surface at an unrelated call.
    (void)::cudaGetLastError();
    return false;
  }
  return true;
}
