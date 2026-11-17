// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <vector>

namespace ocudu {

/// DU low executor configuration.
struct du_low_worker_config {
  bool     is_sequential_mode_active;
  unsigned max_pucch_concurrency;
  unsigned max_pusch_and_srs_concurrency;
  unsigned max_pdsch_concurrency;
  /// Number of downlink antennas indexed by cell. The vector size must match the number of cells.
  std::vector<unsigned> cell_nof_dl_antennas;
  /// Number of uplink antennas indexed by cell. The vector size must match the number of cells.
  std::vector<unsigned> cell_nof_ul_antennas;
  /// Whether to enable task tracing.
  bool executor_tracing_enable;
};

} // namespace ocudu
