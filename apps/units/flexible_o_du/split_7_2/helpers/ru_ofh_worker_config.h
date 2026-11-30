// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/support/executors/unique_thread.h"
#include <vector>

namespace ocudu {

/// RU OFH executor configuration.
struct ru_ofh_worker_config {
  /// Number of cells.
  unsigned nof_cells;
  /// RU timing CPU affinity mask.
  os_sched_affinity_bitmask ru_timing_cpu;
  /// Vector of affinities for the txrx workers.
  std::vector<os_sched_affinity_bitmask> txrx_affinities;
  /// Downlink eAxC (RU DL port) identifiers configured for each cell.
  std::vector<std::vector<unsigned>> dl_eaxc_per_sector;
};

} // namespace ocudu
