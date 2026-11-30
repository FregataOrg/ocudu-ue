// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Polar rate dematching and decoding on the GPU, as per TS 38.212, Section 5.3.1.

#include "ocudu/cuda/adt/cuda_copy.h"
#include "ocudu/cuda/adt/device_vector.h"
#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_decoder.h"
#include <cuda_runtime.h>
#include <string>

namespace ocudu {
namespace cuda {

namespace {

/// \brief Threads of the decoding block that walk the decoder schedule.
///
/// The schedule is walked by a single warp, because its steps exchange partial results through
/// warp primitives.
constexpr int polar_decoder_threads = 32;

/// \brief Threads a decoding block is launched with.
///
/// The dematching and the buffer initialisation that precede the schedule stride over the
/// codeword, so the block is wider than the warp that follows them.
constexpr int polar_decoder_launch_threads = 256;

__host__ __device__ inline __half clamp_half(float v)
{
  v = fminf(fmaxf(v, -127.0f), 127.0f);
  return __float2half(v);
}

__device__ inline __half polar_f(__half ax, __half ay)
{
  float x   = __half2float(ax);
  float y   = __half2float(ay);
  float mag = fminf(fabsf(x), fabsf(y));
  return __float2half((x * y < 0.0f) ? -mag : mag);
}

__device__ inline __half polar_g(__half ax, __half ay, uint8_t b)
{
  float x = __half2float(ax);
  float y = __half2float(ay);
  return clamp_half(b ? (y - x) : (y + x));
}

__device__ __forceinline__ int polar_alpha_offset(int stage)
{
  return (1 << stage) - 1;
}

__device__ __forceinline__ float polar_warp_sum(float value)
{
  for (int offset = polar_decoder_threads / 2; offset > 0; offset >>= 1) {
    value += __shfl_down_sync(0xffffffff, value, offset);
  }
  return value;
}

__device__ __forceinline__ int polar_warp_xor(int value)
{
  for (int offset = polar_decoder_threads / 2; offset > 0; offset >>= 1) {
    value ^= __shfl_down_sync(0xffffffff, value, offset);
  }
  return value;
}

__device__ __forceinline__ void polar_warp_min_abs(float& min_abs, int& min_idx)
{
  for (int offset = polar_decoder_threads / 2; offset > 0; offset >>= 1) {
    float other_abs = __shfl_down_sync(0xffffffff, min_abs, offset);
    int   other_idx = __shfl_down_sync(0xffffffff, min_idx, offset);
    if ((other_abs < min_abs) || ((other_abs == min_abs) && (other_idx < min_idx))) {
      min_abs = other_abs;
      min_idx = other_idx;
    }
  }
}

__device__ __half polar_rate_dematch_y_llr(int y_idx, const __half* input, const polar_code_config* cfg)
{
  int E = cfg->E;
  int N = cfg->N;
  int K = cfg->K;

  if (E >= N) {
    float sum = 0.0f;
    for (int e_idx = y_idx; e_idx < E; e_idx += N) {
      int in_idx = (cfg->ibil == polar_ibil::present) ? cfg->ch_output_for_input[e_idx] : e_idx;
      sum += __half2float(input[in_idx]);
    }
    return clamp_half(sum);
  }

  if (16 * K <= 7 * E) {
    if (y_idx < N - E) {
      return __float2half(0.0f);
    }
    int e_idx  = y_idx - (N - E);
    int in_idx = (cfg->ibil == polar_ibil::present) ? cfg->ch_output_for_input[e_idx] : e_idx;
    return input[in_idx];
  }

  if (y_idx < E) {
    int in_idx = (cfg->ibil == polar_ibil::present) ? cfg->ch_output_for_input[y_idx] : y_idx;
    return input[in_idx];
  }
  return __float2half(127.0f);
}

__device__ void
polar_execute_ssc_schedule(__half* alpha, uint8_t* beta, uint8_t* decoded, const polar_code_config* cfg, int tid)
{
  for (uint16_t op_idx = 0; op_idx < cfg->nof_ssc_ops; ++op_idx) {
    uint8_t op    = cfg->ssc_op_type[op_idx];
    int     stage = cfg->ssc_op_stage[op_idx];
    int     start = cfg->ssc_op_start[op_idx];
    int     len   = 1 << stage;
    int     half  = len >> 1;

    if (op == polar_ssc_op_rate_0) {
      // Output and beta are initialized to zero once per block.
      continue;
    } else if (op == polar_ssc_op_rate_1) {
      const __half* node_alpha = alpha + polar_alpha_offset(stage);
      for (int i = tid; i < len; i += polar_decoder_threads) {
        uint8_t hard       = static_cast<uint8_t>(__half2float(node_alpha[i]) <= 0.0f);
        decoded[start + i] = hard;
        beta[start + i]    = hard;
      }
      __syncwarp();
      for (int step = 1; step < len; step <<= 1) {
        int group = step << 1;
        for (int i = tid; i < len; i += polar_decoder_threads) {
          if ((i % group) < step) {
            decoded[start + i] ^= decoded[start + i + step];
          }
        }
        __syncwarp();
      }
    } else if (op == polar_ssc_op_rep) {
      const __half* node_alpha = alpha + polar_alpha_offset(stage);
      float         sum        = 0.0f;
      for (int i = tid; i < len; i += polar_decoder_threads) {
        sum += __half2float(node_alpha[i]);
      }
      sum     = polar_warp_sum(sum);
      int bit = __shfl_sync(0xffffffff, static_cast<int>(sum <= 0.0f), 0);
      for (int i = tid; i < len; i += polar_decoder_threads) {
        beta[start + i] = static_cast<uint8_t>(bit);
      }
      if (tid == 0) {
        decoded[start + len - 1] = static_cast<uint8_t>(bit);
      }
    } else if (op == polar_ssc_op_spc) {
      const __half* node_alpha = alpha + polar_alpha_offset(stage);
      int           parity     = 0;
      float         min_abs    = 1.0e20f;
      int           min_idx    = 0;
      for (int i = tid; i < len; i += polar_decoder_threads) {
        float   value   = __half2float(node_alpha[i]);
        uint8_t hard    = static_cast<uint8_t>(value <= 0.0f);
        beta[start + i] = hard;
        parity ^= hard;
        float abs_value = fabsf(value);
        if ((abs_value < min_abs) || ((abs_value == min_abs) && (i < min_idx))) {
          min_abs = abs_value;
          min_idx = i;
        }
      }
      parity = polar_warp_xor(parity);
      polar_warp_min_abs(min_abs, min_idx);
      int flip     = __shfl_sync(0xffffffff, parity & 1, 0);
      int flip_idx = __shfl_sync(0xffffffff, min_idx, 0);
      if (flip && tid == (flip_idx & (polar_decoder_threads - 1))) {
        beta[start + flip_idx] ^= 1U;
      }
      __syncwarp();
      for (int i = tid; i < len; i += polar_decoder_threads) {
        decoded[start + i] = beta[start + i];
      }
      __syncwarp();
      for (int step = 1; step < len; step <<= 1) {
        int group = step << 1;
        for (int i = tid; i < len; i += polar_decoder_threads) {
          if ((i % group) < step) {
            decoded[start + i] ^= decoded[start + i + step];
          }
        }
        __syncwarp();
      }
    } else if (op == polar_ssc_op_f) {
      const __half* parent_alpha = alpha + polar_alpha_offset(stage);
      __half*       child_alpha  = alpha + polar_alpha_offset(stage - 1);
      for (int i = tid; i < half; i += polar_decoder_threads) {
        child_alpha[i] = polar_f(parent_alpha[i], parent_alpha[half + i]);
      }
    } else if (op == polar_ssc_op_g) {
      const __half* parent_alpha = alpha + polar_alpha_offset(stage);
      __half*       child_alpha  = alpha + polar_alpha_offset(stage - 1);
      for (int i = tid; i < half; i += polar_decoder_threads) {
        child_alpha[i] = polar_g(parent_alpha[i], parent_alpha[half + i], beta[start + i]);
      }
    } else if (op == polar_ssc_op_g0) {
      const __half* parent_alpha = alpha + polar_alpha_offset(stage);
      __half*       child_alpha  = alpha + polar_alpha_offset(stage - 1);
      for (int i = tid; i < half; i += polar_decoder_threads) {
        child_alpha[i] = clamp_half(__half2float(parent_alpha[half + i]) + __half2float(parent_alpha[i]));
      }
    } else if (op == polar_ssc_op_combine) {
      for (int i = tid; i < half; i += polar_decoder_threads) {
        beta[start + i] ^= beta[start + half + i];
      }
    }
    __syncwarp();
  }
}

__global__ void polar_rate_dematch_decode_sc_kernel(uint8_t* output, const __half* input, const polar_code_config* cfg)
{
  __shared__ __half  alpha[(2 * polar_max_n) - 1];
  __shared__ uint8_t beta[polar_max_n];

  int tid         = threadIdx.x;
  int root_offset = polar_alpha_offset(cfg->n);
  for (int y_idx = tid; y_idx < cfg->N; y_idx += blockDim.x) {
    alpha[root_offset + cfg->block_interleaver[y_idx]] = polar_rate_dematch_y_llr(y_idx, input, cfg);
  }
  for (int i = tid; i < cfg->N; i += blockDim.x) {
    output[i] = 0;
    beta[i]   = 0;
  }
  __syncthreads();
  if (tid < polar_decoder_threads) {
    polar_execute_ssc_schedule(alpha, beta, output, cfg, tid);
  }
}

__device__ __forceinline__ uint32_t polar_uci_crc_polynomial(int crc_order)
{
  return (crc_order == 6) ? 0x61U : 0xe21U;
}

__device__ __forceinline__ uint32_t polar_uci_crc_update(uint32_t remainder, uint8_t bit, int crc_order)
{
  uint32_t highbit = 1U << crc_order;
  remainder        = (remainder << 1U) | static_cast<uint32_t>(bit & 1U);
  if ((remainder & highbit) != 0U) {
    remainder ^= polar_uci_crc_polynomial(crc_order);
  }
  return remainder;
}

__device__ uint32_t polar_uci_crc_finalize(uint32_t remainder, int crc_order)
{
  uint32_t highbit = 1U << crc_order;
  for (int bit_idx = 0; bit_idx != crc_order; ++bit_idx) {
    remainder <<= 1U;
    if ((remainder & highbit) != 0U) {
      remainder ^= polar_uci_crc_polynomial(crc_order);
    }
  }
  return remainder & (highbit - 1U);
}

__global__ void polar_uci_rate_dematch_decode_crc_kernel(uci_decode_result*       result,
                                                         const __half*            input,
                                                         const polar_code_config* cfg,
                                                         int                      nof_payload_bits,
                                                         int                      nof_filler_bits,
                                                         int                      crc_order)
{
  __shared__ __half  alpha[(2 * polar_max_n) - 1];
  __shared__ uint8_t beta[polar_max_n];
  __shared__ uint8_t decoded[polar_max_n];

  int  tid   = threadIdx.x;
  bool valid = result && input && cfg && nof_payload_bits > 0 &&
               nof_payload_bits <= polar_uci_max_codeblock_payload_bits && nof_filler_bits >= 0 &&
               (crc_order == 6 || crc_order == 11) && cfg->K == (nof_payload_bits + nof_filler_bits + crc_order);

  if (tid == 0 && result) {
    result->nof_bits = static_cast<uint16_t>(max(0, min(nof_payload_bits, polar_uci_max_codeblock_payload_bits)));
    result->status   = 0;
    result->decoded  = 0;
    for (int i = 0; i < result->nof_bits; ++i) {
      result->payload[i] = 0;
    }
  }
  if (!valid) {
    return;
  }

  int root_offset = polar_alpha_offset(cfg->n);
  for (int y_idx = tid; y_idx < cfg->N; y_idx += blockDim.x) {
    alpha[root_offset + cfg->block_interleaver[y_idx]] = polar_rate_dematch_y_llr(y_idx, input, cfg);
  }
  for (int i = tid; i < cfg->N; i += blockDim.x) {
    decoded[i] = 0;
    beta[i]    = 0;
  }
  __syncthreads();
  if (tid < polar_decoder_threads) {
    polar_execute_ssc_schedule(alpha, beta, decoded, cfg, tid);
  }

  if (tid == 0) {
    int      dealloc_idx  = 0;
    int      payload_idx  = 0;
    int      pc_idx       = 0;
    int      message_size = nof_payload_bits + nof_filler_bits + crc_order;
    uint32_t remainder    = 0;
    for (int i = 0; i != cfg->N && dealloc_idx != message_size; ++i) {
      if (cfg->frozen_mask[i] != 0U) {
        continue;
      }
      if (pc_idx < cfg->n_pc && i == cfg->pc_set[pc_idx]) {
        ++pc_idx;
        continue;
      }
      uint8_t bit = decoded[i] & 1U;
      remainder   = polar_uci_crc_update(remainder, bit, crc_order);
      if (dealloc_idx >= nof_filler_bits && payload_idx < nof_payload_bits) {
        result->payload[payload_idx++] = bit;
      }
      ++dealloc_idx;
    }
    uint32_t checksum = polar_uci_crc_finalize(remainder, crc_order);
    result->status    = (dealloc_idx == message_size && payload_idx == nof_payload_bits && checksum == 0U) ? 1U : 0U;
    result->decoded   = 1U;
  }
}
} // namespace

/// State of a decoder, holding the code on the host and its device copy.
class polar_decoder::impl
{
public:
  polar_code_config                host_config = {};
  device_vector<polar_code_config> device_config;
};

cuda_expected<polar_decoder> polar_decoder::create()
{
  auto state = std::make_unique<impl>();

  cuda_expected<device_vector<polar_code_config>> device_config = device_vector<polar_code_config>::create(1);
  if (!device_config.has_value()) {
    return make_unexpected(device_config.error());
  }
  state->device_config = std::move(device_config.value());

  return polar_decoder(std::move(state));
}

polar_decoder::polar_decoder() = default;

polar_decoder::polar_decoder(std::unique_ptr<impl> state_) : state(std::move(state_)) {}

polar_decoder::~polar_decoder() = default;

polar_decoder::polar_decoder(polar_decoder&& other) noexcept = default;

polar_decoder& polar_decoder::operator=(polar_decoder&& other) noexcept = default;

bool polar_decoder::is_valid() const
{
  return (state != nullptr) && !state->device_config.empty();
}

cuda_result polar_decoder::configure(const polar_code_config& config, const cuda_stream& stream)
{
  if (!is_valid()) {
    return make_unexpected(std::string("The polar decoder holds no state"));
  }
  if ((config.N <= 0) || (config.N > polar_max_n) || (config.E <= 0) || (config.E > polar_max_e)) {
    return make_unexpected(std::string("The polar code sizes are outside what the decoder supports"));
  }

  state->host_config = config;

  return copy_to_device_async(state->device_config, span<const polar_code_config>(&state->host_config, 1), stream);
}

cuda_result polar_decoder::decode(uint8_t* d_output, const __half* d_llrs, const cuda_stream& stream)
{
  if (!is_valid()) {
    return make_unexpected(std::string("The polar decoder holds no state"));
  }
  if ((d_output == nullptr) || (d_llrs == nullptr)) {
    return make_unexpected(std::string("The polar decoder buffers are not allocated"));
  }

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  polar_rate_dematch_decode_sc_kernel<<<1, polar_decoder_launch_threads, 0, native_stream>>>(
      d_output, d_llrs, state->device_config.data());

  return check_last_cuda_error("polar rate dematching and decoding");
}

cuda_result polar_decoder::decode_uci(uci_decode_result* d_result,
                                      const __half*      d_llrs,
                                      int                nof_payload_bits,
                                      int                nof_filler_bits,
                                      int                crc_order,
                                      const cuda_stream& stream)
{
  if (!is_valid()) {
    return make_unexpected(std::string("The polar decoder holds no state"));
  }
  if ((d_result == nullptr) || (d_llrs == nullptr)) {
    return make_unexpected(std::string("The polar decoder buffers are not allocated"));
  }
  if ((nof_payload_bits <= 0) || (nof_payload_bits > polar_uci_max_codeblock_payload_bits) || (nof_filler_bits < 0)) {
    return make_unexpected(std::string("The uplink control payload sizes are outside what the decoder supports"));
  }
  if ((crc_order != 6) && (crc_order != 11)) {
    return make_unexpected(std::string("The uplink control checksum is neither 6 nor 11 bits"));
  }
  if (state->host_config.K != (nof_payload_bits + nof_filler_bits + crc_order)) {
    return make_unexpected(std::string("The payload, filler and checksum sizes do not add up to the code size"));
  }

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  polar_uci_rate_dematch_decode_crc_kernel<<<1, polar_decoder_launch_threads, 0, native_stream>>>(
      d_result, d_llrs, state->device_config.data(), nof_payload_bits, nof_filler_bits, crc_order);

  return check_last_cuda_error("polar uplink control decoding");
}

} // namespace cuda
} // namespace ocudu
