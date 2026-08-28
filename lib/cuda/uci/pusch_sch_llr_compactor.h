// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Separating the shared channel from the control payloads it shares a grant with.
///
/// An uplink grant carries the shared channel. It may also carry acknowledgements and channel
/// state reports, which the transmitter places in resource elements of that same grant. Each
/// resource element then carries the shared channel or 1 control payload, never both.
///
/// Before the shared channel is decoded, the resource elements holding it have to be gathered into
/// a buffer of their own. A control payload is kept out of that buffer in one of 2 ways: the
/// shared channel was rate matched around the resource elements the payload took, or the payload
/// overwrote them and the receiver has to erase them. The functions here do the gathering and the
/// erasing on the device, so that the ratios never travel to the host in between.
///
/// Every buffer named \c _half holds half precision log-likelihood ratios. Every function enqueues
/// its work on a stream and returns without waiting for it.

#pragma once

#include "polar.h"
#include <cstddef>
#include <cstdint>
#include <cuda_runtime.h>

/// \brief Gathers the resource elements of the shared channel into 1 contiguous buffer.
///
/// The shared channel occupies a subset of the resource elements of the grant. This function copies
/// the ratios of that subset into a buffer of their own, in the order the decoder expects.
///
/// Some of those resource elements carry an acknowledgement placeholder rather than shared channel
/// data. The transmitter punctured the shared channel there, so the receiver must not read those
/// positions as data. Listing them in \c d_sch_erasure_re_indices writes a ratio of zero instead
/// which the decoder treats as no information rather than as a bit of either value.
///
/// \param[in]  d_full_llrs_half         Ratios of every resource element of the grant.
/// \param[out] d_sch_llrs_half          Gathered ratios, of \c nof_sch_re times \c nof_bits_per_re
///                                      entries.
/// \param[in]  d_sch_re_indices         Resource elements the shared channel occupies.
/// \param[in]  nof_sch_re               Number of those resource elements.
/// \param[in]  nof_bits_per_re          Number of ratios each resource element carries.
/// \param[in]  stream                   Stream the work is enqueued on.
/// \param[in]  d_sch_erasure_re_indices Resource elements to erase, in ascending order, or null to
///                                      erase none.
/// \param[in]  nof_sch_erasure_re       Number of resource elements to erase.
///
/// \remark The erasure list is searched by bisection, therefore the list must be sorted.
///
/// \remark Enqueues nothing when \c nof_sch_re or \c nof_bits_per_re is zero.
void pusch_compact_sch_llrs_half(const void*  d_full_llrs_half,
                                 void*        d_sch_llrs_half,
                                 const int*   d_sch_re_indices,
                                 unsigned     nof_sch_re,
                                 unsigned     nof_bits_per_re,
                                 cudaStream_t stream,
                                 const int*   d_sch_erasure_re_indices = nullptr,
                                 unsigned     nof_sch_erasure_re       = 0);

/// Outcome of decoding 1 control payload on the device. The short block decoders fill in at most
/// the first 11 payload entries, and the polar decoder fills in more.
using pusch_uci_short_decode_result = polar_uci_decode_result_t;

/// \brief Decodes 1 short block control payload from ratios that are already contiguous.
///
/// \param[in]  d_llrs_half      Ratios of the payload, already gathered.
/// \param[in]  nof_llrs         Number of those ratios.
/// \param[in]  nof_payload_bits Payload size, from 1 to 11 bits.
/// \param[in]  bits_per_symbol  Modulation order which determines where the repeated copies of a short
///                              codeword land.
/// \param[out] d_result         Outcome, as a \ref pusch_uci_short_decode_result in device memory.
///                              \c decoded reports that the decoder reached a verdict.
///                              \c status reports that the verdict is trusted.
/// \param[in]  stream           Stream the work is enqueued on.
///
/// \remark Runs on a single thread because a short block payload is at most 11 bits and the work
/// does not divide usefully.
///
/// \remark Enqueues nothing when a pointer is null or a size is zero. A caller that does not
/// initialise \c d_result therefore has to distinguish a skipped call from a completed one.
void pusch_decode_uci_short_block_half(const void*  d_llrs_half,
                                       unsigned     nof_llrs,
                                       unsigned     nof_payload_bits,
                                       unsigned     bits_per_symbol,
                                       void*        d_result,
                                       cudaStream_t stream);

/// \brief Decodes the acknowledgement and the first channel state report directly from the ratios
/// of the whole grant.
///
/// Saves gathering each payload into a buffer of its own first: each decoder reads the ratios it
/// needs through its own list of resource elements.
///
/// \param[in]  d_full_llrs_half       Ratios of every resource element of the grant.
/// \param[in]  d_harq_ack_re_indices  Resource elements the acknowledgement occupies, in ascending
///                                    order.
/// \param[in]  nof_harq_ack_re        Number of those resource elements.
/// \param[in]  nof_harq_ack_bits      Acknowledgement size, from 1 to 11 bits.
/// \param[out] d_harq_ack_result      Acknowledgement outcome, or null to skip that decode.
/// \param[in]  d_csi_part1_re_indices Resource elements the channel state report occupies, in
///                                    ascending order.
/// \param[in]  nof_csi_part1_re       Number of those resource elements.
/// \param[in]  nof_csi_part1_bits     Report size, from 1 to 11 bits.
/// \param[out] d_csi_part1_result     Report outcome, or null to skip that decode.
/// \param[in]  nof_bits_per_re        Number of ratios each resource element carries.
/// \param[in]  bits_per_symbol        Modulation order.
/// \param[in]  stream                 Stream the work is enqueued on.
void pusch_decode_uci_short_blocks_from_full_half(const void*  d_full_llrs_half,
                                                  const int*   d_harq_ack_re_indices,
                                                  unsigned     nof_harq_ack_re,
                                                  unsigned     nof_harq_ack_bits,
                                                  void*        d_harq_ack_result,
                                                  const int*   d_csi_part1_re_indices,
                                                  unsigned     nof_csi_part1_re,
                                                  unsigned     nof_csi_part1_bits,
                                                  void*        d_csi_part1_result,
                                                  unsigned     nof_bits_per_re,
                                                  unsigned     bits_per_symbol,
                                                  cudaStream_t stream);

/// \brief Gathers the shared channel and decodes both control payloads, in a single launch.
///
/// Does the work of \ref pusch_compact_sch_llrs_half and
/// \ref pusch_decode_uci_short_blocks_from_full_half together. Both read the same ratios, so
/// running them in 1 launch reads those ratios once instead of twice, and replaces 3 kernel
/// launches with 1.
///
/// \param[in]  d_full_llrs_half         Ratios of every resource element of the grant.
/// \param[out] d_sch_llrs_half          Gathered shared channel ratios.
/// \param[in]  d_sch_re_indices         Resource elements the shared channel occupies.
/// \param[in]  nof_sch_re               Number of those resource elements.
/// \param[in]  d_harq_ack_re_indices    Resource elements the acknowledgement occupies, in
///                                      ascending order.
/// \param[in]  nof_harq_ack_re          Number of those resource elements.
/// \param[in]  nof_harq_ack_bits        Acknowledgement size, from 1 to 11 bits.
/// \param[out] d_harq_ack_result        Acknowledgement outcome, or null to skip that decode.
/// \param[in]  d_csi_part1_re_indices   Resource elements the channel state report occupies, in
///                                      ascending order.
/// \param[in]  nof_csi_part1_re         Number of those resource elements.
/// \param[in]  nof_csi_part1_bits       Report size, from 1 to 11 bits.
/// \param[out] d_csi_part1_result       Report outcome, or null to skip that decode.
/// \param[in]  nof_bits_per_re          Number of ratios each resource element carries.
/// \param[in]  bits_per_symbol          Modulation order.
/// \param[in]  stream                   Stream the work is enqueued on.
/// \param[in]  d_sch_erasure_re_indices Resource elements of the shared channel to erase, in
///                                      ascending order, or null to erase none.
/// \param[in]  nof_sch_erasure_re       Number of resource elements to erase.
///
/// \remark The gathering is spread across the whole launch while each control payload is decoded
/// by a single thread. The decodes therefore add a fixed cost rather than one that grows with the
/// grant.
///
/// \remark Enqueues nothing when a shared channel pointer is null, or when \c nof_sch_re,
/// \c nof_bits_per_re or \c bits_per_symbol is zero. The control payloads are not decoded in that
/// case either even when their own arguments are valid.
void pusch_compact_sch_and_decode_uci_short_blocks_half(const void*  d_full_llrs_half,
                                                        void*        d_sch_llrs_half,
                                                        const int*   d_sch_re_indices,
                                                        unsigned     nof_sch_re,
                                                        const int*   d_harq_ack_re_indices,
                                                        unsigned     nof_harq_ack_re,
                                                        unsigned     nof_harq_ack_bits,
                                                        void*        d_harq_ack_result,
                                                        const int*   d_csi_part1_re_indices,
                                                        unsigned     nof_csi_part1_re,
                                                        unsigned     nof_csi_part1_bits,
                                                        void*        d_csi_part1_result,
                                                        unsigned     nof_bits_per_re,
                                                        unsigned     bits_per_symbol,
                                                        cudaStream_t stream,
                                                        const int*   d_sch_erasure_re_indices = nullptr,
                                                        unsigned     nof_sch_erasure_re       = 0);
