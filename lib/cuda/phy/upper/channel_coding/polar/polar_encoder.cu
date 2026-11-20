// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Polar encoding and rate matching on the GPU, as per TS 38.212, Section 5.3.1.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_encoder.h"
#include <cuda_runtime.h>
#include <string>

namespace ocudu {
namespace cuda {

namespace {

/// Threads the encoding kernel is launched with.
constexpr int polar_encoder_threads = 256;

__global__ void polar_encode_rate_match_kernel(uint8_t* output, const uint8_t* input, const polar_code_config* cfg)
{
  __shared__ uint8_t bits[polar_max_n];
  int                N   = cfg->N;
  int                E   = cfg->E;
  int                K   = cfg->K;
  int                tid = threadIdx.x;

  for (int i = tid; i < N; i += blockDim.x) {
    bits[i] = input[i] & 1U;
  }
  __syncthreads();

  for (int step = 1; step < N; step <<= 1) {
    int group = step << 1;
    for (int i = tid; i < N; i += blockDim.x) {
      if ((i % group) < step) {
        bits[i] ^= bits[i + step];
      }
    }
    __syncthreads();
  }

  for (int out_idx = tid; out_idx < E; out_idx += blockDim.x) {
    int e_idx = (cfg->ibil == polar_ibil::present) ? cfg->ch_input_for_output[out_idx] : out_idx;
    int y_idx;
    if (E >= N) {
      y_idx = e_idx % N;
    } else if (16 * K <= 7 * E) {
      y_idx = N - E + e_idx;
    } else {
      y_idx = e_idx;
    }
    output[out_idx] = bits[cfg->block_interleaver[y_idx]];
  }
}
} // namespace

/// State of an encoder, holding the code on the host and its device copy.
class polar_encoder::impl
{
public:
  polar_code_config                host_config = {};
  device_vector<polar_code_config> device_config;
};

cuda_expected<polar_encoder> polar_encoder::create()
{
  auto state = std::make_unique<impl>();

  cuda_expected<device_vector<polar_code_config>> device_config = device_vector<polar_code_config>::create(1);
  if (!device_config.has_value()) {
    return make_unexpected(device_config.error());
  }
  state->device_config = std::move(device_config.value());

  return polar_encoder(std::move(state));
}

polar_encoder::polar_encoder() = default;

polar_encoder::polar_encoder(std::unique_ptr<impl> state_) : state(std::move(state_)) {}

polar_encoder::~polar_encoder() = default;

polar_encoder::polar_encoder(polar_encoder&& other) noexcept = default;

polar_encoder& polar_encoder::operator=(polar_encoder&& other) noexcept = default;

bool polar_encoder::is_valid() const
{
  return (state != nullptr) && !state->device_config.empty();
}

cuda_result polar_encoder::configure(const polar_code_config& config, const cuda_stream& stream)
{
  if (!is_valid()) {
    return make_unexpected(std::string("The polar encoder holds no state"));
  }
  if ((config.N <= 0) || (config.N > polar_max_n) || (config.E <= 0) || (config.E > polar_max_e)) {
    return make_unexpected(std::string("The polar code sizes are outside what the encoder supports"));
  }

  state->host_config = config;

  return copy_to_device_async(state->device_config, span<const polar_code_config>(&state->host_config, 1), stream);
}

cuda_result polar_encoder::encode_rate_match(uint8_t* d_output, const uint8_t* d_input, const cuda_stream& stream)
{
  if (!is_valid()) {
    return make_unexpected(std::string("The polar encoder holds no state"));
  }
  if ((d_output == nullptr) || (d_input == nullptr)) {
    return make_unexpected(std::string("The polar encoder buffers are not allocated"));
  }

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  polar_encode_rate_match_kernel<<<1, polar_encoder_threads, 0, native_stream>>>(
      d_output, d_input, state->device_config.data());

  return check_last_cuda_error("polar encoding and rate matching");
}

} // namespace cuda
} // namespace ocudu
