// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "vkFFT.h"
#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/cuda_event.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/adt/pinned_vector.h"
#include "ocudu/cuda/phy/lower/modulation/ofdm_symbol_demodulator.h"
#include <cstring>
#include <cuComplex.h>
#include <cuda.h>
#include <cuda_runtime.h>

using namespace ocudu;
using namespace ocudu::cuda;

namespace {

/// Number of threads per block the demodulation kernels are launched with.
constexpr int THREADS = 256;

/// \brief Symbol shape as the extraction kernel indexes it.
///
/// The public configuration uses unsigned values, while the kernel indexes with signed arithmetic,
/// so the values are converted once on the host. The phase compensation arrives multiplied by the
/// scaling of the transform, which saves a multiplication per subcarrier.
struct extract_config {
  int   grid_ports[SYMBOL_DEMODULATOR_MAX_PORTS];
  float phase_real[SYMBOL_DEMODULATOR_MAX_SYMBOLS];
  float phase_imag[SYMBOL_DEMODULATOR_MAX_SYMBOLS];
  int   dft_size;
  int   nof_subcarriers;
  int   nof_ports;
  int   grid_nof_subcarriers;
  int   grid_nof_symbols;
  int   initial_grid_symbol;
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

/// Multiplies two single precision complex values.
__device__ __forceinline__ cuFloatComplex multiply(cuFloatComplex lhs, cuFloatComplex rhs)
{
  return make_cuFloatComplex(lhs.x * rhs.x - lhs.y * rhs.y, lhs.x * rhs.y + lhs.y * rhs.x);
}

/// Returns the bin of the transform a subcarrier counted from the lowest frequency is held in.
__device__ __forceinline__ int transform_bin(int subcarrier, int half_grid, int dft_size)
{
  return subcarrier - half_grid + ((subcarrier < half_grid) ? dft_size : 0);
}

/// Widens the samples of every transform window to single precision.
__global__ void __launch_bounds__(THREADS) load_windows_kernel(cuFloatComplex* __restrict__ d_frequency,
                                                               const int16_t* __restrict__ d_windows,
                                                               int   dft_size,
                                                               int   nof_batches,
                                                               float input_scale)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= dft_size * nof_batches) {
    return;
  }

  // The real and the imaginary part of a sample are adjacent and the pair is aligned to four bytes.
  int32_t packed = *reinterpret_cast<const int32_t*>(d_windows + 2 * index);
  d_frequency[index] =
      make_cuFloatComplex(static_cast<float>(static_cast<int16_t>(packed & 0xffff)) * input_scale,
                          static_cast<float>(static_cast<int16_t>((packed >> 16) & 0xffff)) * input_scale);
}

/// Builds the phase the transform window offset leaves on each bin of the transform.
__global__ void build_window_phase_kernel(cuFloatComplex* __restrict__ d_window_phase, int dft_size, int window_offset)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= dft_size) {
    return;
  }

  float angle = static_cast<float>(window_offset) * 6.28318530717958647692F * static_cast<float>(index) /
                static_cast<float>(dft_size);
  float sine   = 0.0F;
  float cosine = 0.0F;
  sincosf(angle, &sine, &cosine);
  d_window_phase[index] = make_cuFloatComplex(cosine, sine);
}

/// \brief Writes the subcarriers of every port and OFDM symbol into the resource grid.
///
/// The transform leaves the negative frequencies at the end of its output, while the grid counts its
/// subcarriers from the lowest frequency, so the two halves swap places. Each subcarrier is rotated
/// by the phase compensation of its symbol, and by the phase the window offset leaves on its bin.
__global__ void __launch_bounds__(THREADS) extract_grid_kernel(uint32_t* __restrict__ d_grid,
                                                               const cuFloatComplex* __restrict__ d_frequency,
                                                               const cuFloatComplex* __restrict__ d_window_phase,
                                                               extract_config config,
                                                               int            nof_symbols)
{
  int index = blockIdx.x * blockDim.x + threadIdx.x;
  if (index >= nof_symbols * config.nof_ports * config.nof_subcarriers) {
    return;
  }

  int subcarrier = index % config.nof_subcarriers;
  int port       = (index / config.nof_subcarriers) % config.nof_ports;
  int symbol     = index / (config.nof_subcarriers * config.nof_ports);
  int source     = transform_bin(subcarrier, config.nof_subcarriers >> 1, config.dft_size);

  cuFloatComplex value = __ldg(&d_frequency[(symbol * config.nof_ports + port) * config.dft_size + source]);
  value                = multiply(value, make_cuFloatComplex(config.phase_real[symbol], config.phase_imag[symbol]));
  if (d_window_phase != nullptr) {
    value = multiply(value, __ldg(&d_window_phase[source]));
  }

  size_t destination =
      (static_cast<size_t>(config.grid_ports[port]) * config.grid_nof_symbols + config.initial_grid_symbol + symbol) *
          config.grid_nof_subcarriers +
      subcarrier;
  d_grid[destination] = complex_to_cbf16(value);
}

/// Returns a description of what makes the configuration unusable, or an empty string.
std::string validate(const ofdm_symbol_demodulator_config& config)
{
  if ((config.dft_size == 0) || (config.nof_subcarriers == 0) || (config.nof_ports == 0) || (config.nof_symbols == 0) ||
      (config.grid_nof_subcarriers == 0) || (config.grid_nof_symbols == 0)) {
    return "The demodulation shape leaves one of its dimensions empty";
  }
  if (config.nof_ports > SYMBOL_DEMODULATOR_MAX_PORTS) {
    return "The demodulation covers more ports than the demodulator supports";
  }
  if (config.nof_symbols > SYMBOL_DEMODULATOR_MAX_SYMBOLS) {
    return "The demodulation covers more OFDM symbols than the demodulator supports";
  }
  if (config.nof_subcarriers > config.dft_size) {
    return "The demodulation extracts more subcarriers than the transform holds";
  }
  if ((config.nof_subcarriers % 2) != 0) {
    return "The demodulation extracts an odd number of subcarriers";
  }
  if (config.nof_subcarriers > config.grid_nof_subcarriers) {
    return "The grid holds fewer subcarriers than the demodulation extracts";
  }
  if (config.window_offset >= config.dft_size) {
    return "The transform window offset reaches past the transform";
  }
  if (config.initial_grid_symbol + config.nof_symbols > config.grid_nof_symbols) {
    return "The demodulated symbols reach past the grid";
  }
  if (config.grid_nof_ports == 0) {
    return "The grid holds no port";
  }
  for (unsigned port = 0; port != config.nof_ports; ++port) {
    if (config.grid_ports[port] >= config.grid_nof_ports) {
      return "A port of the demodulation is written past the grid";
    }
  }

  return {};
}

/// Converts the symbol shape into the form the extraction kernel indexes.
extract_config make_extract_config(const ofdm_symbol_demodulator_config& config, span<const cf_t> phase_compensation)
{
  extract_config converted = {};
  for (unsigned port = 0; port != config.nof_ports; ++port) {
    converted.grid_ports[port] = static_cast<int>(config.grid_ports[port]);
  }
  for (unsigned symbol = 0; symbol != config.nof_symbols; ++symbol) {
    converted.phase_real[symbol] = phase_compensation[symbol].real() * config.dft_scale;
    converted.phase_imag[symbol] = phase_compensation[symbol].imag() * config.dft_scale;
  }
  converted.dft_size             = static_cast<int>(config.dft_size);
  converted.nof_subcarriers      = static_cast<int>(config.nof_subcarriers);
  converted.nof_ports            = static_cast<int>(config.nof_ports);
  converted.grid_nof_subcarriers = static_cast<int>(config.grid_nof_subcarriers);
  converted.grid_nof_symbols     = static_cast<int>(config.grid_nof_symbols);
  converted.initial_grid_symbol  = static_cast<int>(config.initial_grid_symbol);
  return converted;
}

} // namespace

/// \brief State of one demodulator.
///
/// The blocks and the transform plan are sized for the configured symbol shape and kept until the
/// shape changes, so that a steady stream of batches performs no allocation.
class ofdm_symbol_demodulator::impl
{
public:
  ~impl() { release_plan(); }

  /// Takes ownership of the event the demodulations are timed with.
  void set_done_event(cuda_event event) { done_event = std::move(event); }

  /// Returns true if a symbol shape is configured.
  bool is_configured() const { return configured; }

  cuda_result configure(const ofdm_symbol_demodulator_config& new_config, const cuda_stream& stream);

  cuda_result demodulate(span<cbf16_t>                  grid,
                         span<const span<const ci16_t>> windows,
                         span<const cf_t>               phase_compensation,
                         float                          input_scale,
                         const cuda_stream&             stream);

  cuda_result wait(std::chrono::microseconds timeout) const { return done_event.wait_for(timeout); }

private:
  /// Builds the transform plan for the configured shape.
  cuda_result build_plan(const cuda_stream& stream);

  /// Builds the phase of the transform window offset for the configured shape.
  cuda_result build_window_phase(const cuda_stream& stream);

  /// Releases the transform plan.
  void release_plan()
  {
    if (vkfft_valid) {
      deleteVkFFT(&vkfft_app);
      std::memset(&vkfft_app, 0, sizeof(vkfft_app));
      vkfft_valid = false;
    }
  }

  /// Symbol shape the blocks and the plan are sized for.
  ofdm_symbol_demodulator_config config = {};
  /// A symbol shape is configured.
  bool configured = false;
  /// Transform windows the demodulation reads.
  device_vector<ci16_t> d_windows;
  /// Input and output of the transform, one batch per port and OFDM symbol.
  device_vector<cuFloatComplex> d_frequency;
  /// Phase the transform window offset leaves on each bin of the transform.
  device_vector<cuFloatComplex> d_window_phase;
  /// Page-locked block the transform windows are staged through.
  pinned_vector<ci16_t> h_windows;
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

cuda_result ofdm_symbol_demodulator::impl::build_plan(const cuda_stream& stream)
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
  configuration.numberBatches       = static_cast<pfUINT>(config.nof_ports) * config.nof_symbols;
  configuration.bufferSize          = &vkfft_buffer_size;
  configuration.buffer              = &vkfft_buffer;
  configuration.makeForwardPlanOnly = 1;
  configuration.normalize           = 0;
  configuration.useLUT              = 1;
  configuration.aimThreads          = 128;

  if (initializeVkFFT(&vkfft_app, configuration) != VKFFT_SUCCESS) {
    std::memset(&vkfft_app, 0, sizeof(vkfft_app));
    return make_unexpected(std::string("Failed to build the uplink transform plan"));
  }
  vkfft_valid = true;

  return {};
}

cuda_result ofdm_symbol_demodulator::impl::build_window_phase(const cuda_stream& stream)
{
  if (config.window_offset == 0) {
    d_window_phase = {};
    return {};
  }

  cuda_expected<device_vector<cuFloatComplex>> phase = device_vector<cuFloatComplex>::create(config.dft_size);
  if (!phase.has_value()) {
    return make_unexpected(phase.error());
  }
  d_window_phase = std::move(phase.value());

  int nof_blocks = (static_cast<int>(config.dft_size) + THREADS - 1) / THREADS;
  build_window_phase_kernel<<<nof_blocks, THREADS, 0, static_cast<::cudaStream_t>(stream.native())>>>(
      d_window_phase.data(), static_cast<int>(config.dft_size), static_cast<int>(config.window_offset));

  return check_last_cuda_error("launch the uplink window phase kernel");
}

cuda_result ofdm_symbol_demodulator::impl::configure(const ofdm_symbol_demodulator_config& new_config,
                                                     const cuda_stream&                    stream)
{
  std::string invalid = validate(new_config);
  if (!invalid.empty()) {
    return make_unexpected(invalid);
  }

  configured = false;
  config     = new_config;

  size_t nof_batches = static_cast<size_t>(config.nof_ports) * config.nof_symbols;
  size_t nof_samples = nof_batches * config.dft_size;

  cuda_expected<device_vector<ci16_t>> windows = device_vector<ci16_t>::create(nof_samples);
  if (!windows.has_value()) {
    return make_unexpected(windows.error());
  }
  cuda_expected<device_vector<cuFloatComplex>> frequency = device_vector<cuFloatComplex>::create(nof_samples);
  if (!frequency.has_value()) {
    return make_unexpected(frequency.error());
  }
  cuda_expected<pinned_vector<ci16_t>> staging = pinned_vector<ci16_t>::create(nof_samples);
  if (!staging.has_value()) {
    return make_unexpected(staging.error());
  }

  // The plan is built for the block it transforms, so the blocks are taken before the plan.
  d_windows   = std::move(windows.value());
  d_frequency = std::move(frequency.value());
  h_windows   = std::move(staging.value());

  cuda_result result = build_plan(stream);
  if (!result.has_value()) {
    return result;
  }
  result = build_window_phase(stream);
  if (!result.has_value()) {
    return result;
  }

  configured = true;

  return {};
}

cuda_result ofdm_symbol_demodulator::impl::demodulate(span<cbf16_t>                  grid,
                                                      span<const span<const ci16_t>> windows,
                                                      span<const cf_t>               phase_compensation,
                                                      float                          input_scale,
                                                      const cuda_stream&             stream)
{
  if (!configured) {
    return make_unexpected(std::string("The demodulator holds no symbol shape"));
  }

  size_t nof_batches = static_cast<size_t>(config.nof_ports) * config.nof_symbols;
  if (windows.size() != nof_batches) {
    return make_unexpected(std::string("The number of transform windows does not match the symbol shape"));
  }
  if (phase_compensation.size() != config.nof_symbols) {
    return make_unexpected(std::string("The phase compensation does not cover the OFDM symbols of the batch"));
  }
  if (grid.size() <
      static_cast<size_t>(config.grid_nof_ports) * config.grid_nof_symbols * config.grid_nof_subcarriers) {
    return make_unexpected(std::string("The grid is smaller than its shape requires"));
  }

  // A copy queued from pageable memory blocks the calling thread for a time the caller cannot bound,
  // so the windows reach the device through the page-locked block.
  for (size_t batch = 0; batch != nof_batches; ++batch) {
    if (windows[batch].size() != config.dft_size) {
      return make_unexpected(std::string("A transform window is not as long as the transform"));
    }
    std::memcpy(h_windows.data() + batch * config.dft_size, windows[batch].data(), config.dft_size * sizeof(ci16_t));
  }

  cuda_result result = copy_to_device_async(d_windows, span<const ci16_t>(h_windows.data(), h_windows.size()), stream);
  if (!result.has_value()) {
    return result;
  }

  auto native     = static_cast<::cudaStream_t>(stream.native());
  int  nof_blocks = (static_cast<int>(d_frequency.size()) + THREADS - 1) / THREADS;
  // The kernel reads the real and the imaginary part of a sample separately.
  load_windows_kernel<<<nof_blocks, THREADS, 0, native>>>(d_frequency.data(),
                                                          reinterpret_cast<const int16_t*>(d_windows.data()),
                                                          static_cast<int>(config.dft_size),
                                                          static_cast<int>(nof_batches),
                                                          input_scale);
  result = check_last_cuda_error("launch the uplink window loading kernel");
  if (!result.has_value()) {
    return result;
  }

  VkFFTLaunchParams launch_params = {};
  launch_params.buffer            = &vkfft_buffer;
  if (VkFFTAppend(&vkfft_app, -1, &launch_params) != VKFFT_SUCCESS) {
    return make_unexpected(std::string("Failed to enqueue the uplink transform"));
  }

  int nof_subcarriers = static_cast<int>(nof_batches * config.nof_subcarriers);
  nof_blocks          = (nof_subcarriers + THREADS - 1) / THREADS;
  // The kernel writes a pair of brain floating point values as one word.
  extract_grid_kernel<<<nof_blocks, THREADS, 0, native>>>(reinterpret_cast<uint32_t*>(grid.data()),
                                                          d_frequency.data(),
                                                          d_window_phase.data(),
                                                          make_extract_config(config, phase_compensation),
                                                          static_cast<int>(config.nof_symbols));
  result = check_last_cuda_error("launch the uplink extraction kernel");
  if (!result.has_value()) {
    return result;
  }

  return done_event.record(stream);
}

cuda_expected<ofdm_symbol_demodulator> ofdm_symbol_demodulator::create()
{
  if (!is_ofdm_symbol_demodulator_available()) {
    return make_unexpected(std::string("No CUDA device is available for the uplink demodulator"));
  }

  auto pimpl = std::make_unique<impl>();

  cuda_expected<cuda_event> done = cuda_event::create();
  if (!done.has_value()) {
    return make_unexpected(done.error());
  }
  pimpl->set_done_event(std::move(done.value()));

  return ofdm_symbol_demodulator(std::move(pimpl));
}

ofdm_symbol_demodulator::ofdm_symbol_demodulator() = default;

ofdm_symbol_demodulator::ofdm_symbol_demodulator(std::unique_ptr<impl> impl_) : pimpl(std::move(impl_)) {}

ofdm_symbol_demodulator::~ofdm_symbol_demodulator() = default;

ofdm_symbol_demodulator::ofdm_symbol_demodulator(ofdm_symbol_demodulator&& other) noexcept = default;

ofdm_symbol_demodulator& ofdm_symbol_demodulator::operator=(ofdm_symbol_demodulator&& other) noexcept = default;

bool ofdm_symbol_demodulator::is_valid() const
{
  return (pimpl != nullptr) && pimpl->is_configured();
}

cuda_result ofdm_symbol_demodulator::configure(const ofdm_symbol_demodulator_config& config, const cuda_stream& stream)
{
  return pimpl->configure(config, stream);
}

cuda_result ofdm_symbol_demodulator::demodulate(span<cbf16_t>                  grid,
                                                span<const span<const ci16_t>> windows,
                                                span<const cf_t>               phase_compensation,
                                                float                          input_scale,
                                                const cuda_stream&             stream)
{
  return pimpl->demodulate(grid, windows, phase_compensation, input_scale, stream);
}

cuda_result ofdm_symbol_demodulator::wait(std::chrono::microseconds timeout) const
{
  return pimpl->wait(timeout);
}

bool ocudu::cuda::is_ofdm_symbol_demodulator_available()
{
  int nof_devices = 0;
  if ((::cudaGetDeviceCount(&nof_devices) != cudaSuccess) || (nof_devices == 0)) {
    // The query leaves the error latched on the context, which would surface at an unrelated call.
    (void)::cudaGetLastError();
    return false;
  }
  return true;
}
