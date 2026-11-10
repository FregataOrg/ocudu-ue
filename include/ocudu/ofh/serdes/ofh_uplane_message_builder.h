// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/ofh/serdes/ofh_uplane_message_properties.h"
#include "ocudu/support/units.h"

namespace ocudu {
namespace ofh {

/// \brief Open Fronthaul User-Plane message builder interface.
///
/// Builds a User Plane message following the O-RAN Open Fronthaul specification.
class uplane_message_builder
{
public:
  /// Default destructor.
  virtual ~uplane_message_builder() = default;

  /// Returns the size of the User-Plane common header plus one section header, in bytes.
  virtual units::bytes get_header_size(const ru_compression_params& params) const = 0;

  /// Returns the size of one User-Plane section header (including udCompHdr and udCompLen when present), in bytes.
  virtual units::bytes get_section_header_size(const ru_compression_params& params) const = 0;

  /// \brief Builds a User-Plane message with the given sections and places the result in \c buffer.
  ///
  /// \param[out] buffer   Buffer where the message will be built.
  /// \param[in]  params   User-Plane message header parameters.
  /// \param[in]  sections User-Plane sections, serialized in the given order.
  /// \return Number of bytes serialized in the buffer.
  virtual unsigned build_message(span<uint8_t>                        buffer,
                                 const uplane_message_params&         params,
                                 span<const uplane_section_tx_params> sections) = 0;
};

} // namespace ofh
} // namespace ocudu
