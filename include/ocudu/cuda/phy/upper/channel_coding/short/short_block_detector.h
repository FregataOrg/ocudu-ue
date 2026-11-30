// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Short block decoding on the GPU, as per TS 38.212, Section 5.3.3.

#pragma once

#include "ocudu/cuda/adt/cuda_error.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/upper/channel_coding/uci_decode_result.h"
#include <cuda_fp16.h>

namespace ocudu {
namespace cuda {

/// Largest payload that the short block codes carry. Longer payloads use the polar code.
constexpr unsigned max_uci_short_bits = 11;

/// Length of a Reed-Muller codeword, before rate matching to the granted resources.
constexpr unsigned max_uci_short_code_bits = 32;

/// \brief Decodes one control payload carried by a short block code.
///
/// A payload of 1 bit uses a repetition code, a payload of 2 bits uses a 3 bit code, and a payload
/// of 3 to \ref max_uci_short_bits bits uses the (32,O) Reed-Muller code of TS 38.212, Table
/// 5.3.3.3-1.
///
/// \param[out] d_result         Outcome in device memory. \c decoded reports that the decoder
///                              reached a verdict, and \c status reports that the payload passed
///                              the detection threshold.
/// \param[in]  d_llrs           Log-likelihood ratios in device memory, of \c nof_llrs entries.
/// \param[in]  nof_llrs         Number of ratios the grant carries for this payload.
/// \param[in]  nof_payload_bits Payload size, from 1 to \ref max_uci_short_bits.
/// \param[in]  bits_per_symbol  Number of bits each modulation symbol carries.
/// \param[in]  stream           Stream the work is enqueued on.
/// \return A successful result, or a description of the error.
///
/// \remark The short block codes carry no checksum, so \c status reports a detection metric above
/// the threshold of the payload size rather than a checksum that matched.
///
/// \remark The launch is asynchronous. The result is readable once the stream has been
/// synchronised.
cuda_result detect_short_block(uci_decode_result* d_result,
                               const __half*      d_llrs,
                               unsigned           nof_llrs,
                               unsigned           nof_payload_bits,
                               unsigned           bits_per_symbol,
                               const cuda_stream& stream);

} // namespace cuda
} // namespace ocudu
