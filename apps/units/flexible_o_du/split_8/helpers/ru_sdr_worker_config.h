// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

/// RU SDR executor configuration.
struct ru_sdr_worker_config {
  /// Lower physical layer thread profiles.
  enum class lower_phy_thread_profile {
    /// Sequential mode - it guarantees that the entire physical layer operates in sequential mode using a single
    /// executor. This mode might not satisfy with real-time timings.
    sequential = 0,
    /// Single task worker for all the baseband processing.
    single,
    /// Two task workers - one for baseband reception and another for baseband transmission.
    dual,
    /// Dedicated task workers for each of the subtasks (transmission, reception and demodulation).
    triple
  };

  lower_phy_thread_profile profile;
  unsigned                 nof_cells;
  /// Enable task tracing.
  bool executor_tracing_enable = false;
};

} // namespace ocudu
