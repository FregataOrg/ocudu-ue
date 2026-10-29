// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <cstdint>

namespace ocudu {
namespace fapi {

/// \brief CONFIG TLV tags, as per SCF-222 Table 3.3.2.4-1.
///
/// Covers the tags that the CONFIG.response reports back to the layer 2. The messages carry their payload in native
/// form rather than tag-length-value encoded, so the tags only name the fields a response refers to.
enum class config_tlv_tag : uint16_t {
  /// Physical cell identifier, in the cell configuration.
  phy_cell_id = 0x100c,
  /// Downlink carrier bandwidth, in the carrier configuration.
  dl_bandwidth = 0x102d,
  /// Slot where a minor reconfiguration applies.
  sfn_slot = 0x103d,
  /// Digital beamforming table.
  beamforming_table = 0x1043,
  /// Single digital precoding matrix.
  precoding_matrix = 0x1044,
  /// Table of digital precoding matrices.
  precoding_table = 0x104b
};

/// Converts a CONFIG TLV tag to its numerical value.
inline uint16_t to_value(config_tlv_tag tag)
{
  return static_cast<uint16_t>(tag);
}

} // namespace fapi
} // namespace ocudu
