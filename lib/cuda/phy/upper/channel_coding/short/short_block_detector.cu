// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Short block decoding on the GPU, as per TS 38.212, Section 5.3.3.

#include "short_block_detector_device.h"
#include "ocudu/cuda/phy/upper/channel_coding/short/short_block_detector.h"
#include <cuda_runtime.h>
#include <string>

namespace ocudu {
namespace cuda {

namespace {

__global__ void detect_short_block_kernel(const __half* __restrict__ llrs,
                                          unsigned           nof_llrs,
                                          unsigned           nof_payload_bits,
                                          unsigned           bits_per_symbol,
                                          uci_decode_result* result)
{
  if (threadIdx.x != 0 || blockIdx.x != 0) {
    return;
  }

  result->nof_bits = static_cast<uint8_t>(min(nof_payload_bits, max_uci_short_bits));
  result->status   = 0;
  result->decoded  = 0;
  for (unsigned i = 0; i != max_uci_short_bits; ++i) {
    result->payload[i] = 1;
  }

  if (nof_payload_bits == 0 || nof_payload_bits > max_uci_short_bits || bits_per_symbol == 0) {
    return;
  }

  unsigned non_zero_count = 0;
  for (unsigned i = 0; i != nof_llrs; ++i) {
    non_zero_count += (__half2float(llrs[i]) != 0.0F) ? 1U : 0U;
  }
  if (non_zero_count < detail::calculate_uci_min_encoded_bits_device(nof_payload_bits)) {
    result->decoded = 1;
    return;
  }
  if (nof_payload_bits <= 2 && nof_llrs < bits_per_symbol) {
    result->decoded = 1;
    return;
  }

  float   tmp[max_uci_short_code_bits] = {};
  float   metric                       = 0.0F;
  uint8_t payload[max_uci_short_bits]  = {};
  if (nof_payload_bits == 1) {
    if (bits_per_symbol > max_uci_short_code_bits) {
      return;
    }
    detail::rate_dematch_short_half(tmp, bits_per_symbol, llrs, nof_llrs);
    payload[0] = (tmp[0] > 0.0F) ? 0 : 1;
    metric     = 1.0F;
  } else if (nof_payload_bits == 2) {
    unsigned tmp_size = 3U * bits_per_symbol;
    if (tmp_size > max_uci_short_code_bits) {
      return;
    }
    detail::rate_dematch_short_half(tmp, tmp_size, llrs, nof_llrs);
    metric = detail::detect_2_device(payload, tmp, tmp_size);
  } else {
    detail::rate_dematch_short_half(tmp, max_uci_short_code_bits, llrs, nof_llrs);
    metric = detail::detect_3_11_device(payload, tmp, nof_payload_bits);
  }

  constexpr float thresholds[max_uci_short_bits] = {
      0.0F, 0.0F, 12.0F, 14.0F, 16.0F, 18.0F, 20.0F, 22.0F, 24.0F, 26.0F, 29.0F};
  for (unsigned i = 0; i != nof_payload_bits; ++i) {
    result->payload[i] = payload[i];
  }
  result->status  = (metric > thresholds[nof_payload_bits - 1]) ? 1 : 0;
  result->decoded = 1;
}
} // namespace

cuda_result detect_short_block(uci_decode_result* d_result,
                               const __half*      d_llrs,
                               unsigned           nof_llrs,
                               unsigned           nof_payload_bits,
                               unsigned           bits_per_symbol,
                               const cuda_stream& stream)
{
  if ((d_result == nullptr) || (d_llrs == nullptr)) {
    return make_unexpected(std::string("The short block detector buffers are not allocated"));
  }
  if (nof_llrs == 0) {
    return make_unexpected(std::string("The short block detector was given no ratios"));
  }
  if ((nof_payload_bits == 0) || (nof_payload_bits > max_uci_short_bits)) {
    return make_unexpected(std::string("The payload size is outside what the short block codes carry"));
  }
  if ((bits_per_symbol == 0) || (bits_per_symbol > max_uci_short_code_bits)) {
    return make_unexpected(std::string("The modulation order is outside what a short block codeword holds"));
  }

  ::cudaStream_t native_stream = static_cast<::cudaStream_t>(stream.native());

  detect_short_block_kernel<<<1, 1, 0, native_stream>>>(d_llrs, nof_llrs, nof_payload_bits, bits_per_symbol, d_result);

  return check_last_cuda_error("short block detection");
}

} // namespace cuda
} // namespace ocudu
