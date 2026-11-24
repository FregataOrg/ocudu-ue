// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Soft bit buffer of a hardware-accelerated PUSCH decoder.

#pragma once

#include "ocudu/adt/span.h"
#include <cstdint>

namespace ocudu {
namespace hal {

/// \brief Soft bit buffer of a PUSCH decoder, allocated by the hardware accelerator.
///
/// The accelerator reads the code block soft bits from this buffer without copying them.
class hw_pusch_decoder_softbits_buffer
{
public:
  /// Frees the buffer.
  virtual ~hw_pusch_decoder_softbits_buffer() = default;

  /// Returns a view of the buffer.
  virtual span<int8_t> get() = 0;
};

} // namespace hal
} // namespace ocudu
