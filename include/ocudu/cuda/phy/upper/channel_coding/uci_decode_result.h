// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Outcome of decoding one uplink control payload on the GPU.

#pragma once

#include "ocudu/cuda/phy/upper/channel_coding/polar/polar_code.h"
#include <cstdint>

namespace ocudu {
namespace cuda {

/// \brief Outcome of decoding one uplink control payload.
///
/// A control payload of 1 to 11 bits uses one of the short block codes and a longer payload uses
/// the polar code. Both decoders report their outcome here, so a caller reads one type whichever
/// code the payload used, and the payload holds what the longer of the two produces.
///
/// \c decoded and \c status answer different questions, and a caller tests both.
struct uci_decode_result {
  /// \brief The decoded payload, one bit per byte.
  ///
  /// A decoder writes the bits it read whether or not it trusts them, so a caller reads them
  /// only when \c status is set.
  uint8_t payload[polar_uci_max_codeblock_payload_bits];
  /// Number of payload bits the decoder wrote.
  uint16_t nof_bits;
  /// Set when the checksum matched, which means the payload can be trusted.
  uint8_t status;
  /// Set when the decoder reached a verdict, whether or not the checksum matched.
  uint8_t decoded;
};

} // namespace cuda
} // namespace ocudu
