// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_accelerator_pusch_dec.h"
#include "ocudu/hal/phy/upper/channel_processors/pusch/hw_pusch_decoder_softbits_buffer.h"
#include <memory>

namespace ocudu {
namespace hal {

/// PUSCH decoder hardware accelerator factory.
class hw_accelerator_pusch_dec_factory
{
public:
  virtual ~hw_accelerator_pusch_dec_factory()                = default;
  virtual std::unique_ptr<hw_accelerator_pusch_dec> create() = 0;

  /// \brief Creates a soft bit buffer that the accelerators read without copying.
  /// \param[in] nof_bytes Buffer size in bytes.
  /// \return A valid buffer, or \c nullptr if the accelerator copies the soft bits from any buffer.
  virtual std::unique_ptr<hw_pusch_decoder_softbits_buffer> create_softbits_buffer(unsigned /**/) { return nullptr; }
};

} // namespace hal
} // namespace ocudu
