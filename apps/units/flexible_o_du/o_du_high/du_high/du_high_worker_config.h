// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

/// DU high executor configuration.
struct du_high_worker_config {
  /// DU-high UE data related tasks queue size.
  unsigned ue_data_tasks_queue_size;
  /// DU high number of cells.
  unsigned nof_cells;
  /// Real-time mode enabled flag.
  bool is_rt_mode_enabled;
  /// Whether to enable task tracing.
  bool executor_tracing_enable;
};

} // namespace ocudu
