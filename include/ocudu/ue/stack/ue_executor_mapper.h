// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/support/executors/task_executor.h"

namespace ocudu::oue {

/// \brief UE task executor mapping.
///
/// The control, uplink and downlink executors are priority lanes of the same serialized UE strand, in that order.
class ue_executor_mapper
{
public:
  virtual ~ue_executor_mapper() = default;

  /// Returns the nonblocking slot and lower-side RLC executor.
  virtual task_executor& rt_executor() = 0;

  /// Returns the control and timer lane of the UE strand.
  virtual task_executor& ctrl_executor() = 0;

  /// Returns the uplink data lane of the UE strand.
  virtual task_executor& ul_data_executor() = 0;

  /// Returns the downlink data lane of the UE strand.
  virtual task_executor& dl_data_executor() = 0;

  /// Returns the DRB crypto executor.
  virtual task_executor& crypto_executor() = 0;

  /// Returns the TUN I/O executor.
  virtual task_executor& io_executor() = 0;

  /// Returns the serialized non-RT executor for RLC buffer recycling.
  virtual task_executor& rlc_cleanup_executor() = 0;
};

} // namespace ocudu::oue
