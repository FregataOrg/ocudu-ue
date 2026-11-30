// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/ofh/compression/compression_params.h"
#include "ocudu/ofh/serdes/ofh_message_properties.h"
#include "ocudu/ran/slot_point.h"

namespace ocudu {
namespace ofh {

/// Open Fronthaul User-Plane section header, shared by the encoder and the decoder.
struct uplane_section_header {
  /// Section identifier.
  unsigned section_id;
  /// Resource block indicator.
  bool is_every_rb_used;
  /// Symbol number increment command.
  bool use_current_symbol_number;
  /// Start PRB.
  unsigned start_prb;
  /// Number of PRBs (though a value of 0 signals more than 255 PRBs in the OFH specification, this field always
  /// contains the real amount of PRBs).
  unsigned nof_prbs;
  /// User data compression header.
  ru_compression_params ud_comp_hdr;
};

/// Open Fronthaul User-Plane message header parameters.
struct uplane_message_params {
  /// Data direction.
  data_direction direction;
  /// Frame, subframe and slot information.
  slot_point slot;
  /// Filter index.
  filter_index_type filter_index;
  /// Symbol identifier.
  unsigned symbol_id;
};

/// Open Fronthaul User-Plane section parameters used to build a message.
struct uplane_section_tx_params {
  /// Section header.
  uplane_section_header header;
  /// IQ samples of the \c header.nof_prbs PRBs of the section.
  span<const cbf16_t> iq;
};

} // namespace ofh
} // namespace ocudu
