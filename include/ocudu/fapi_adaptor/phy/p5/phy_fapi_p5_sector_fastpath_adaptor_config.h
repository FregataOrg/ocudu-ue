// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once
#include "ocudu/fapi/p5/phy_capabilities.h"
#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include "ocudu/ocudulog/logger.h"
#include <memory>

namespace ocudu {

class upper_phy_operation_controller;
class task_executor;

namespace fapi_adaptor {

/// PHY-FAPI P5 sector fastpath adaptor configuration.
struct phy_fapi_p5_sector_fastpath_adaptor_config {
  /// Sector identifier.
  unsigned sector_id;
  /// \brief Capabilities reported in the PARAM.response message.
  ///
  /// The upper physical layer does not report capabilities of its own, so the adaptor reports these on its behalf.
  fapi::phy_capabilities caps;
};

/// PHY-FAPI P5 sector fastpath adaptor dependencies.
struct phy_fapi_p5_sector_fastpath_adaptor_dependencies {
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Executor.
  task_executor& executor;
  /// Upper PHY operation controller.
  upper_phy_operation_controller& upper_phy_controller;
  /// Repository that holds the precoding table of the cell.
  std::shared_ptr<precoding_codebook_repository> pm_repo;
};

} // namespace fapi_adaptor
} // namespace ocudu
