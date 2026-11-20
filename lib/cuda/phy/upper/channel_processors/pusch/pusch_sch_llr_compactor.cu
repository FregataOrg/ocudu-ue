// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Separating the shared channel from the control payloads it shares a grant with.

#include "../../channel_coding/short/short_block_detector_device.h"
#include "ocudu/cuda/phy/upper/channel_processors/pusch/pusch_sch_llr_compactor.h"
#include <cuda_runtime.h>
#include <string>

namespace ocudu {
namespace cuda {

namespace {

/// Threads a gathering block is launched with.
constexpr unsigned compactor_block_size = 256;

__global__ void compact_sch_llrs_kernel(const __half* __restrict__ full_llrs,
                                        __half* __restrict__ sch_llrs,
                                        const int* __restrict__ sch_re_indices,
                                        unsigned nof_sch_llrs,
                                        unsigned nof_bits_per_re,
                                        const int* __restrict__ sch_erasure_re_indices,
                                        unsigned nof_sch_erasure_re)
{
  unsigned dst_idx = blockIdx.x * blockDim.x + threadIdx.x;
  if (dst_idx >= nof_sch_llrs) {
    return;
  }

  unsigned sch_re_idx = dst_idx / nof_bits_per_re;
  unsigned bit_idx    = dst_idx - sch_re_idx * nof_bits_per_re;
  unsigned src_re_idx = static_cast<unsigned>(sch_re_indices[sch_re_idx]);
  bool     erase      = (sch_erasure_re_indices != nullptr) &&
               detail::contains_sorted_re_index(sch_erasure_re_indices, nof_sch_erasure_re, src_re_idx);
  sch_llrs[dst_idx] = erase ? __float2half(0.0F) : full_llrs[src_re_idx * nof_bits_per_re + bit_idx];
}

__global__ void compact_sch_llrs_and_detect_uci_kernel(const __half* __restrict__ full_llrs,
                                                       __half* __restrict__ sch_llrs,
                                                       const int* __restrict__ sch_re_indices,
                                                       unsigned nof_sch_llrs,
                                                       const int* __restrict__ harq_ack_re_indices,
                                                       unsigned           nof_harq_ack_re,
                                                       unsigned           nof_harq_ack_bits,
                                                       uci_decode_result* harq_ack_result,
                                                       const int* __restrict__ csi_part1_re_indices,
                                                       unsigned           nof_csi_part1_re,
                                                       unsigned           nof_csi_part1_bits,
                                                       uci_decode_result* csi_part1_result,
                                                       unsigned           nof_bits_per_re,
                                                       unsigned           bits_per_symbol,
                                                       const int* __restrict__ sch_erasure_re_indices,
                                                       unsigned nof_sch_erasure_re)
{
  unsigned dst_idx = blockIdx.x * blockDim.x + threadIdx.x;
  if (dst_idx < nof_sch_llrs) {
    unsigned sch_re_idx = dst_idx / nof_bits_per_re;
    unsigned bit_idx    = dst_idx - sch_re_idx * nof_bits_per_re;
    unsigned src_re_idx = static_cast<unsigned>(sch_re_indices[sch_re_idx]);
    bool     erase      = (sch_erasure_re_indices != nullptr) &&
                 detail::contains_sorted_re_index(sch_erasure_re_indices, nof_sch_erasure_re, src_re_idx);
    sch_llrs[dst_idx] = erase ? __float2half(0.0F) : full_llrs[src_re_idx * nof_bits_per_re + bit_idx];
  }

  if (blockIdx.x == 0 && threadIdx.x == 0) {
    if (harq_ack_result) {
      detail::decode_short_block_indexed(full_llrs,
                                         harq_ack_re_indices,
                                         nof_harq_ack_re,
                                         nof_harq_ack_bits,
                                         nof_bits_per_re,
                                         bits_per_symbol,
                                         harq_ack_result);
    }
    if (csi_part1_result) {
      detail::decode_short_block_indexed(full_llrs,
                                         csi_part1_re_indices,
                                         nof_csi_part1_re,
                                         nof_csi_part1_bits,
                                         nof_bits_per_re,
                                         bits_per_symbol,
                                         csi_part1_result);
    }
  }
}
} // namespace

namespace {

/// Reports the arguments that both entry points share.
cuda_result
validate_compaction(const __half* d_sch_llrs, const __half* d_full_llrs, const pusch_sch_llr_compaction_config& config)
{
  if ((d_sch_llrs == nullptr) || (d_full_llrs == nullptr)) {
    return make_unexpected(std::string("The shared channel ratio buffers are not allocated"));
  }
  if ((config.nof_sch_re != 0) && (config.d_sch_re_indices == nullptr)) {
    return make_unexpected(std::string("The shared channel resource elements are not listed"));
  }
  if ((config.nof_sch_erasure_re != 0) && (config.d_sch_erasure_re_indices == nullptr)) {
    return make_unexpected(std::string("The resource elements to erase are not listed"));
  }
  if (config.nof_bits_per_re == 0) {
    return make_unexpected(std::string("A resource element carries no ratios"));
  }

  return {};
}

} // namespace

cuda_result compact_sch_llrs(__half*                                d_sch_llrs,
                             const __half*                          d_full_llrs,
                             const pusch_sch_llr_compaction_config& config,
                             const cuda_stream&                     stream)
{
  cuda_result validation = validate_compaction(d_sch_llrs, d_full_llrs, config);
  if (!validation.has_value()) {
    return validation;
  }
  if (config.nof_sch_re == 0) {
    return {};
  }

  unsigned nof_sch_llrs = config.nof_sch_re * config.nof_bits_per_re;
  unsigned grid_size    = (nof_sch_llrs + compactor_block_size - 1) / compactor_block_size;

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  compact_sch_llrs_kernel<<<grid_size, compactor_block_size, 0, native_stream>>>(d_full_llrs,
                                                                                 d_sch_llrs,
                                                                                 config.d_sch_re_indices,
                                                                                 nof_sch_llrs,
                                                                                 config.nof_bits_per_re,
                                                                                 config.d_sch_erasure_re_indices,
                                                                                 config.nof_sch_erasure_re);

  return check_last_cuda_error("shared channel ratio gathering");
}

cuda_result compact_sch_llrs_and_detect_uci(__half*                                d_sch_llrs,
                                            const __half*                          d_full_llrs,
                                            const pusch_sch_llr_compaction_config& config,
                                            const pusch_uci_field&                 harq_ack,
                                            const pusch_uci_field&                 csi_part1,
                                            const cuda_stream&                     stream)
{
  cuda_result validation = validate_compaction(d_sch_llrs, d_full_llrs, config);
  if (!validation.has_value()) {
    return validation;
  }
  if (config.bits_per_symbol == 0) {
    return make_unexpected(std::string("The modulation carries no bits per symbol"));
  }
  for (const pusch_uci_field& field : {harq_ack, csi_part1}) {
    if (field.d_result == nullptr) {
      continue;
    }
    if (field.d_re_indices == nullptr) {
      return make_unexpected(std::string("The control payload resource elements are not listed"));
    }
    if ((field.nof_bits == 0) || (field.nof_bits > max_uci_short_bits)) {
      return make_unexpected(std::string("The control payload size is outside what the short block codes carry"));
    }
  }
  if (config.nof_sch_re == 0) {
    return {};
  }

  unsigned nof_sch_llrs = config.nof_sch_re * config.nof_bits_per_re;
  unsigned grid_size    = (nof_sch_llrs + compactor_block_size - 1) / compactor_block_size;

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  compact_sch_llrs_and_detect_uci_kernel<<<grid_size, compactor_block_size, 0, native_stream>>>(
      d_full_llrs,
      d_sch_llrs,
      config.d_sch_re_indices,
      nof_sch_llrs,
      harq_ack.d_re_indices,
      harq_ack.nof_re,
      harq_ack.nof_bits,
      harq_ack.d_result,
      csi_part1.d_re_indices,
      csi_part1.nof_re,
      csi_part1.nof_bits,
      csi_part1.d_result,
      config.nof_bits_per_re,
      config.bits_per_symbol,
      config.d_sch_erasure_re_indices,
      config.nof_sch_erasure_re);

  return check_last_cuda_error("shared channel gathering and control payload detection");
}

} // namespace cuda
} // namespace ocudu
