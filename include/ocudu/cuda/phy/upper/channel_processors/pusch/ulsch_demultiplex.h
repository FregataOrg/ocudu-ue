// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Uplink shared channel demultiplexing on the GPU, as per TS 38.212, Section 6.2.7.
///
/// The generic ulsch_demultiplex separates the shared channel from the control payloads over the
/// codeword, with a mask of the resource elements each one takes. The functions here separate them
/// over the ratios, with the indices of those resource elements, on the device.
///
/// An uplink grant carries the shared channel. It may also carry acknowledgements and channel
/// state reports, which the transmitter places in resource elements of that same grant. Each
/// resource element then carries the shared channel or one control payload, never both.
///
/// Before the shared channel is decoded, the resource elements holding it have to be gathered into
/// a buffer of their own. A control payload is kept out of that buffer in one of two ways: the
/// shared channel was rate matched around the resource elements the payload took, or the payload
/// overwrote them and the receiver has to erase them. The functions here do the gathering and the
/// erasing on the device, so that the ratios never travel to the host in between.
///
/// Every function enqueues its work on a stream and returns without waiting for it.

#pragma once

#include "ocudu/cuda/adt/cuda_error.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/upper/channel_coding/uci_decode_result.h"
#include <cuda_fp16.h>

namespace ocudu {
namespace cuda {

/// Resource elements of a grant that the shared channel occupies.
struct ulsch_demultiplex_config {
  /// Resource elements the shared channel occupies.
  const int* d_sch_re_indices = nullptr;
  /// Number of those resource elements.
  unsigned nof_sch_re = 0;
  /// Number of ratios each resource element carries.
  unsigned nof_bits_per_re = 0;
  /// Number of bits each modulation symbol carries. Only the control payloads use it.
  unsigned bits_per_symbol = 0;
  /// \brief Resource elements of the shared channel to erase, in ascending order.
  ///
  /// The transmitter punctured the shared channel at these positions to place an acknowledgement,
  /// so the receiver must not read them as data. Listing them writes a ratio of zero instead,
  /// which the decoder treats as no information rather than as a bit of either value. Leave it
  /// null to erase none.
  ///
  /// \remark The list is searched by bisection, therefore it is sorted.
  const int* d_sch_erasure_re_indices = nullptr;
  /// Number of resource elements to erase.
  unsigned nof_sch_erasure_re = 0;
};

/// One control payload the grant carries inside the shared channel.
struct ulsch_uci_field {
  /// Resource elements the payload occupies, in ascending order.
  const int* d_re_indices = nullptr;
  /// Number of those resource elements.
  unsigned nof_re = 0;
  /// Payload size, from 1 to \ref max_uci_short_bits.
  unsigned nof_bits = 0;
  /// Outcome in device memory, or null to skip this payload.
  uci_decode_result* d_result = nullptr;
};

/// \brief Gathers the resource elements of the shared channel into one contiguous buffer.
///
/// The shared channel occupies a subset of the resource elements of the grant. This function
/// copies the ratios of that subset into a buffer of their own, in the order the decoder expects.
///
/// \param[out] d_sch_llrs  Gathered ratios, of \c nof_sch_re times \c nof_bits_per_re entries.
/// \param[in]  d_full_llrs Ratios of every resource element of the grant.
/// \param[in]  config      Resource elements to gather and resource elements to erase.
/// \param[in]  stream      Stream the work is enqueued on.
/// \return A successful result, or a description of the error.
///
/// \remark Enqueues nothing and reports success when the grant carries no shared channel.
cuda_result demultiplex_sch_llrs(__half*                         d_sch_llrs,
                                 const __half*                   d_full_llrs,
                                 const ulsch_demultiplex_config& config,
                                 const cuda_stream&              stream);

/// \brief Gathers the shared channel and decodes both control payloads, in a single launch.
///
/// Both the gathering and the decoding read the same ratios, so running them in one launch reads
/// those ratios once instead of twice, and replaces three kernel launches with one.
///
/// \param[out] d_sch_llrs  Gathered shared channel ratios.
/// \param[in]  d_full_llrs Ratios of every resource element of the grant.
/// \param[in]  config      Resource elements to gather and resource elements to erase.
/// \param[in]  harq_ack    Acknowledgement to decode, or a field whose \c d_result is null to skip
///                         it.
/// \param[in]  csi_part1   Channel state report to decode, or a field whose \c d_result is null to
///                         skip it.
/// \param[in]  stream      Stream the work is enqueued on.
/// \return A successful result, or a description of the error.
///
/// \remark The gathering is spread across the whole launch while each control payload is decoded
/// by a single thread. The decodes therefore add a fixed cost rather than one that grows with the
/// grant.
///
/// \remark The control payloads are decoded only when the shared channel is gathered. A grant that
/// carries no shared channel leaves both payloads untouched.
cuda_result demultiplex_and_detect_uci(__half*                         d_sch_llrs,
                                       const __half*                   d_full_llrs,
                                       const ulsch_demultiplex_config& config,
                                       const ulsch_uci_field&          harq_ack,
                                       const ulsch_uci_field&          csi_part1,
                                       const cuda_stream&              stream);

} // namespace cuda
} // namespace ocudu
