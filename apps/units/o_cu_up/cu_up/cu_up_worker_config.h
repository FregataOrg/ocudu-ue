// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <cstdint>

namespace ocudu {

/// CU-UP executor configuration.
struct cu_up_worker_config {
  unsigned max_nof_ue_strands = 16;
  /// UE task queue size.
  uint32_t dl_ue_executor_queue_size   = 2048;
  uint32_t ul_ue_executor_queue_size   = 2048;
  uint32_t ctrl_ue_executor_queue_size = 2048;
  /// Maximum batch size used in CU-UP strands.
  unsigned strand_batch_size = 256;
  /// Wether to offload socket TX to a dedicated strand.
  bool dedicated_io_ul_strand = true;
  /// Whether to enable task tracing.
  bool executor_tracing_enable = false;
  /// Whether to skip CU-UP executors when executors logging is enabled application wide.
  bool skip_cu_up_executor = true;
};

} // namespace ocudu
