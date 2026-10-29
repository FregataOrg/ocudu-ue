// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ran/precoding_beamforming_composite.h"
#include <cstdint>
#include <vector>

namespace ocudu {
namespace fapi {

/// \brief Precoding matrix table, as per SCF-222 Table 3.3.7-3.
///
/// Signalled in the CONFIG.request message as TLV 0x104b. A precoding matrix index addresses one entry. Writing an
/// index that already holds a matrix overwrites it, as per SCF-222 Section 3.3.7.
struct precoding_matrix_table {
  /// Precoding configurations, indexed by the precoding matrix index.
  std::vector<precoding_beamforming_composite> matrices;
};

/// \brief One precoding matrix and the index it occupies, as per SCF-222 Table 3.3.7-2.
///
/// Signalled in the CONFIG.request message as TLV 0x1044. Writing an index that already holds a matrix overwrites
/// it, as per SCF-222 Section 3.3.7.
struct precoding_matrix_entry {
  /// Index the matrix occupies in the precoding table.
  uint16_t pm_idx;
  /// Precoding configuration stored at that index.
  precoding_beamforming_composite matrix;
};

/// \brief Activation time of a minor reconfiguration, as per SCF-222 CONFIG TLV 0x103d.
///
/// Gives the slot where a CONFIG.request sent while the PHY is running takes effect, as per SCF-222 Section 2.1.5.
struct sfn_slot_activation {
  /// Earliest system frame number available.
  static constexpr uint16_t SFN_ASAP = 0xffff;
  /// Earliest slot available.
  static constexpr uint8_t SLOT_ASAP = 0xff;

  /// System frame number where the new configuration applies.
  uint16_t sfn = SFN_ASAP;
  /// Slot index where the new configuration applies.
  uint8_t slot = SLOT_ASAP;
};

} // namespace fapi
} // namespace ocudu
