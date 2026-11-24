// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Device side short block decoding, as per TS 38.212, Section 5.3.3.
///
/// The kernel that decodes a control payload on its own and the kernel that decodes one while
/// separating the shared channel from it share these functions. The build compiles each
/// translation unit on its own, so the functions live in a header rather than in one of them.

#pragma once

#include "ocudu/cuda/phy/upper/channel_coding/short/short_block_detector.h"
#include <cstdint>
#include <cuda_fp16.h>
#include <math_constants.h>

namespace ocudu {
namespace cuda {
namespace detail {

/// Basis sequences of the (32,O) Reed-Muller code, as per TS 38.212 table 5.3.3.3-1. Row n
/// holds the sequence that payload bit n contributes to the codeword.
///
/// \remark Both indices of this table are loop counters so every thread of a warp reads the
/// same entry at the same time and constant memory serves them all in a single read. A table
/// read at an index taken from the received data is different: each thread reads its own entry
/// and constant memory serves those reads one after another. Such a table is copied into shared
/// memory once at kernel entry and read from there, which is what the CRC kernels of
/// lib/cuda/phy/upper/channel_coding/crc.cu do with their byte tables.
static __device__ __constant__ uint8_t uci_short_basis[max_uci_short_bits][max_uci_short_code_bits] = {
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 1, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 0, 1, 1, 1, 0, 1, 0, 0, 1, 0},
    {0, 1, 0, 1, 1, 0, 1, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 1, 1, 1, 0},
    {0, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 0, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 0, 0, 1, 0, 1, 1, 0, 1, 1, 0},
    {0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0},
    {0, 0, 1, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 1, 1, 1, 0},
    {0, 0, 0, 0, 1, 1, 0, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0, 1, 0, 1, 1, 0},
    {0, 0, 1, 1, 0, 1, 1, 1, 0, 0, 0, 1, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0},
    {0, 1, 1, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 0, 0, 0, 1, 0}};

/// \brief Returns the smallest number of encoded bits that can carry a payload of the given size.
///
/// \param[in] nof_payload_bits Payload size, from 1 to \ref max_uci_short_bits.
/// \return The smallest encoded size or 0 if the payload size is outside the supported range.
///
/// \remark The device counterpart of calculate_uci_min_encoded_bits(), which the host uses. Both
/// functions return the same value for the same payload size.
inline __device__ unsigned calculate_uci_min_encoded_bits_device(unsigned nof_payload_bits)
{
  constexpr unsigned min_small_block_rm_size[max_uci_short_bits] = {2, 3, 9, 10, 11, 12, 13, 14, 14, 15, 17};
  if (nof_payload_bits == 0 || nof_payload_bits > max_uci_short_bits) {
    return 0;
  }
  return min_small_block_rm_size[nof_payload_bits - 1];
}

/// \brief Returns true if a resource element index appears in a sorted list of indices.
///
/// \param[in] re_indices List of resource element indices, in ascending order.
/// \param[in] nof_re     Length of the list.
/// \param[in] re_index   Index to search for.
/// \return True if the index is in the list, false otherwise.
///
/// \remark The search is binary so a kernel can test each resource element of a grant against
/// the control channel allocation without scanning the whole list.
inline __device__ bool contains_sorted_re_index(const int* re_indices, unsigned nof_re, unsigned re_index)
{
  unsigned low  = 0;
  unsigned high = nof_re;
  while (low != high) {
    unsigned mid       = low + (high - low) / 2;
    unsigned candidate = static_cast<unsigned>(re_indices[mid]);
    if (candidate < re_index) {
      low = mid + 1;
    } else {
      high = mid;
    }
  }
  return (low != nof_re) && (static_cast<unsigned>(re_indices[low]) == re_index);
}

/// \brief Reads 1 log-likelihood ratio of the control channel from the full set of ratios.
///
/// The control channel occupies a subset of the resource elements of the grant listed in
/// \c re_indices. This function converts a position within that subset into a position within the
/// full set so that no copy of the control channel ratios has to be made first.
///
/// \param[in] full_llrs       Log-likelihood ratios of every resource element of the grant.
/// \param[in] re_indices      Resource elements the control channel occupies.
/// \param[in] llr_index       Position within the control channel.
/// \param[in] nof_bits_per_re Number of ratios carried by each resource element.
/// \return The requested ratio, as a single precision value.
inline __device__ float
read_indexed_uci_llr(const __half* full_llrs, const int* re_indices, unsigned llr_index, unsigned nof_bits_per_re)
{
  unsigned re_index  = llr_index / nof_bits_per_re;
  unsigned bit_index = llr_index - re_index * nof_bits_per_re;
  return __half2float(full_llrs[static_cast<unsigned>(re_indices[re_index]) * nof_bits_per_re + bit_index]);
}

/// \brief Undoes the rate matching applied to a short block codeword.
///
/// Rate matching fits a codeword to the granted resources. A grant smaller than the codeword
/// truncates it while a grant larger than the codeword repeats it from the start. This function
/// reverses both: the first copy is taken as is and every later copy is added to it, so that
/// repeated transmissions of a bit combine into a single stronger ratio.
///
/// \param[out] output          Ratios of 1 codeword. Positions that the grant did not reach are set
///                             to zero.
/// \param[in]  output_size     Codeword length.
/// \param[in]  full_llrs       Log-likelihood ratios of every resource element of the grant.
/// \param[in]  re_indices      Resource elements the control channel occupies.
/// \param[in]  input_size      Number of ratios the control channel carries.
/// \param[in]  nof_bits_per_re Number of ratios each resource element carries.
inline __device__ void rate_dematch_short_half_indexed(float*        output,
                                                       unsigned      output_size,
                                                       const __half* full_llrs,
                                                       const int*    re_indices,
                                                       unsigned      input_size,
                                                       unsigned      nof_bits_per_re)
{
  for (unsigned i = 0; i != output_size; ++i) {
    output[i] = 0.0F;
  }

  unsigned nof_copy = min(input_size, output_size);
  for (unsigned i = 0; i != nof_copy; ++i) {
    output[i] = read_indexed_uci_llr(full_llrs, re_indices, i, nof_bits_per_re);
  }

  if (input_size <= output_size) {
    return;
  }

  unsigned offset = output_size;
  while (offset != input_size) {
    unsigned block_size = min(output_size, input_size - offset);
    for (unsigned i = 0; i != block_size; ++i) {
      output[i] += read_indexed_uci_llr(full_llrs, re_indices, offset + i, nof_bits_per_re);
    }
    offset += block_size;
  }
}

/// \brief Detects a payload of exactly 2 bits, which TS 38.212 section 5.3.3.2 carries in 3 code
/// bits.
///
/// The 3 code bits are transmitted twice, at positions fixed by the modulation order. Both copies
/// of each code bit are added together first. The result is then correlated against all 4
/// codewords, and the codeword with the largest correlation wins.
///
/// \param[out] output     The 2 detected bits.
/// \param[in]  input      Dematched ratios of the codeword.
/// \param[in]  input_size Number of ratios, which is 3 when the copies are already combined.
/// \return A detection metric, described at \ref detect_3_11_device.
inline __device__ float detect_2_device(uint8_t* output, const float* input, unsigned input_size)
{
  float llr[3] = {};

  if (input_size == 3) {
    llr[0] = input[0];
    llr[1] = input[1];
    llr[2] = input[2];
  } else {
    unsigned step = input_size / 3 - 2;
    llr[0]        = input[0] + input[step + 3];
    llr[1]        = input[1] + input[2 * step + 4];
    llr[2]        = input[step + 2] + input[2 * step + 5];
  }

  constexpr int table[4][3] = {{1, 1, 1}, {-1, 1, -1}, {1, -1, -1}, {-1, -1, 1}};

  unsigned max_idx    = 0;
  float    max_metric = -CUDART_INF_F;
  for (unsigned cdwd_idx = 0; cdwd_idx != 4; ++cdwd_idx) {
    float metric = 0.0F;
    for (unsigned i = 0; i != 3; ++i) {
      metric += llr[i] * static_cast<float>(table[cdwd_idx][i]);
    }
    if (metric > max_metric) {
      max_metric = metric;
      max_idx    = cdwd_idx;
    }
  }

  output[0] = static_cast<uint8_t>(max_idx & 1U);
  output[1] = static_cast<uint8_t>((max_idx >> 1U) & 1U);

  float norm_sqr = 0.0F;
  for (unsigned i = 0; i != 3; ++i) {
    norm_sqr += llr[i] * llr[i];
  }
  if (norm_sqr == 0.0F) {
    return 0.0F;
  }

  float metric_sqr = max_metric * max_metric;
  float denom      = 3.0F * norm_sqr - metric_sqr;
  return (denom > 0.0F) ? (2.0F * metric_sqr / denom) : CUDART_INF_F;
}

/// \brief Detects a payload of 3 to 11 bits, carried by the (32,O) Reed-Muller code.
///
/// Every possible payload is encoded and correlated against the received ratios, and the payload
/// with the largest correlation wins. Only half of the payloads are built explicitly: inverting a
/// payload inverts its codeword, so the correlation of the other half is the same value with the
/// opposite sign. The sign of the winning correlation therefore recovers the first payload bit.
///
/// \param[out] output           The detected bits, least significant first.
/// \param[in]  input            Dematched ratios of the codeword, of length
///                              \ref max_uci_short_code_bits.
/// \param[in]  nof_payload_bits Payload size, from 3 to \ref max_uci_short_bits.
/// \return A detection metric: the energy the winning codeword accounts for, divided by the energy
///         it leaves unexplained. The metric grows as the received signal matches 1 codeword more
///         closely than the others, and the caller compares it against a threshold to decide
///         whether the payload was sent at all. Ratios that carry no energy explain nothing, so
///         they score zero rather than the infinity a perfect match scores.
inline __device__ float detect_3_11_device(uint8_t* output, const float* input, unsigned nof_payload_bits)
{
  unsigned nof_codewords = 1U << (nof_payload_bits - 1U);

  unsigned max_idx    = 0;
  float    max_metric = -CUDART_INF_F;
  uint8_t  bit0       = 0;
  for (unsigned cdwd_idx = 0; cdwd_idx != nof_codewords; ++cdwd_idx) {
    unsigned value  = 2U * cdwd_idx;
    float    metric = 0.0F;

    for (unsigned bit = 0; bit != max_uci_short_code_bits; ++bit) {
      uint8_t code_bit = 0;
      for (unsigned msg_bit = 0; msg_bit != max_uci_short_bits; ++msg_bit) {
        if (((value >> msg_bit) & 1U) != 0U) {
          code_bit ^= uci_short_basis[msg_bit][bit];
        }
      }
      metric += input[bit] * (code_bit ? -1.0F : 1.0F);
    }

    float metric_abs = fabsf(metric);
    if (metric_abs > max_metric) {
      max_metric = metric_abs;
      max_idx    = cdwd_idx;
      bit0       = static_cast<uint8_t>(metric < 0.0F);
    }
  }

  unsigned detected = 2U * max_idx + bit0;
  for (unsigned i = 0; i != nof_payload_bits; ++i) {
    output[i] = static_cast<uint8_t>((detected >> i) & 1U);
  }

  float norm_sqr = 0.0F;
  for (unsigned i = 0; i != max_uci_short_code_bits; ++i) {
    norm_sqr += input[i] * input[i];
  }
  if (norm_sqr == 0.0F) {
    return 0.0F;
  }

  float metric_sqr = max_metric * max_metric;
  float denom      = static_cast<float>(max_uci_short_code_bits) * norm_sqr - metric_sqr;
  return (denom > 0.0F) ? ((static_cast<float>(max_uci_short_code_bits - 1) * metric_sqr) / denom) : CUDART_INF_F;
}

/// \brief Decodes 1 short block payload from the ratios of a grant.
///
/// Selects the code from the payload size, undoes the rate matching, and detects the payload.
///
/// The result carries 2 separate flags. \c decoded reports that the decoder reached a verdict, and
/// \c status reports that the verdict is trusted, which happens when the detection metric passes
/// the threshold for the payload size. The payload carries the detected bits either way, so a
/// caller reads them only when \c status is set. The payload is filled with ones before the
/// detection runs, so a result the decoder gave up on carries no bits of an earlier grant.
///
/// The decoder also gives up before detecting anything when the grant carries fewer non-zero
/// ratios than the shortest codeword needs. This happens when the scheduler placed the control
/// channel on resource elements that were erased, and it is reported as a verdict of not trusted
/// rather than as an error.
///
/// \param[in]  full_llrs        Log-likelihood ratios of every resource element of the grant.
/// \param[in]  re_indices       Resource elements the control channel occupies, in ascending order.
/// \param[in]  nof_re           Number of those resource elements.
/// \param[in]  nof_payload_bits Payload size, from 1 to \ref max_uci_short_bits.
/// \param[in]  nof_bits_per_re  Number of ratios carried by each resource element.
/// \param[in]  bits_per_symbol  Modulation order which determines where the repeated copies of a short
///                              codeword land.
/// \param[out] result           Detected payload and the 2 flags described above.
inline __device__ void decode_short_block_indexed(const __half*      full_llrs,
                                                  const int*         re_indices,
                                                  unsigned           nof_re,
                                                  unsigned           nof_payload_bits,
                                                  unsigned           nof_bits_per_re,
                                                  unsigned           bits_per_symbol,
                                                  uci_decode_result* result)
{
  result->nof_bits = static_cast<uint8_t>(min(nof_payload_bits, max_uci_short_bits));
  result->status   = 0;
  result->decoded  = 0;
  for (unsigned i = 0; i != max_uci_short_bits; ++i) {
    result->payload[i] = 1;
  }

  if (!full_llrs || !re_indices || nof_re == 0 || nof_payload_bits == 0 || nof_payload_bits > max_uci_short_bits ||
      nof_bits_per_re == 0 || bits_per_symbol == 0) {
    return;
  }

  unsigned nof_llrs       = nof_re * nof_bits_per_re;
  unsigned non_zero_count = 0;
  for (unsigned i = 0; i != nof_llrs; ++i) {
    non_zero_count += (read_indexed_uci_llr(full_llrs, re_indices, i, nof_bits_per_re) != 0.0F) ? 1U : 0U;
  }
  if (non_zero_count < calculate_uci_min_encoded_bits_device(nof_payload_bits)) {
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
    rate_dematch_short_half_indexed(tmp, bits_per_symbol, full_llrs, re_indices, nof_llrs, nof_bits_per_re);
    payload[0] = (tmp[0] > 0.0F) ? 0 : 1;
    metric     = 1.0F;
  } else if (nof_payload_bits == 2) {
    unsigned tmp_size = 3U * bits_per_symbol;
    if (tmp_size > max_uci_short_code_bits) {
      return;
    }
    rate_dematch_short_half_indexed(tmp, tmp_size, full_llrs, re_indices, nof_llrs, nof_bits_per_re);
    metric = detect_2_device(payload, tmp, tmp_size);
  } else {
    rate_dematch_short_half_indexed(tmp, max_uci_short_code_bits, full_llrs, re_indices, nof_llrs, nof_bits_per_re);
    metric = detect_3_11_device(payload, tmp, nof_payload_bits);
  }

  constexpr float thresholds[max_uci_short_bits] = {
      0.0F, 0.0F, 12.0F, 14.0F, 16.0F, 18.0F, 20.0F, 22.0F, 24.0F, 26.0F, 29.0F};
  for (unsigned i = 0; i != nof_payload_bits; ++i) {
    result->payload[i] = payload[i];
  }
  result->status  = (metric > thresholds[nof_payload_bits - 1]) ? 1 : 0;
  result->decoded = 1;
}

/// \brief Rate dematches a codeword whose ratios are contiguous.
///
/// The grant carries the codeword repeated as many times as it fits, so the repetitions are
/// summed into one codeword before detection.
///
/// \param[out] output      Dematched ratios, of \c output_size entries.
/// \param[in]  output_size Length of the codeword before rate matching.
/// \param[in]  input       Ratios the grant carries, of \c input_size entries.
/// \param[in]  input_size  Number of ratios the grant carries.
///
/// \remark See rate_dematch_short_half_indexed() for the variant that reads ratios scattered
/// across the grant.
inline __device__ void
rate_dematch_short_half(float* output, unsigned output_size, const __half* input, unsigned input_size)
{
  for (unsigned i = 0; i != output_size; ++i) {
    output[i] = 0.0F;
  }

  unsigned nof_copy = min(input_size, output_size);
  for (unsigned i = 0; i != nof_copy; ++i) {
    output[i] = __half2float(input[i]);
  }

  if (input_size <= output_size) {
    return;
  }

  unsigned offset = output_size;
  while (offset != input_size) {
    unsigned block_size = min(output_size, input_size - offset);
    for (unsigned i = 0; i != block_size; ++i) {
      output[i] += __half2float(input[offset + i]);
    }
    offset += block_size;
  }
}

} // namespace detail
} // namespace cuda
} // namespace ocudu
