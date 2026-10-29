// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/static_vector.h"
#include "ocudu/fapi/cell_config.h"
#include "ocudu/fapi/common/error_code.h"
#include "ocudu/fapi/p5/phy_capabilities.h"
#include "ocudu/fapi/p5/precoding_tables.h"
#include <optional>

namespace ocudu {
namespace fapi {

/// Maximum number of precoding matrices carried in a single CONFIG.request.
static constexpr unsigned MAX_NOF_PM_ENTRIES_PER_REQUEST = 16;

/// Maximum number of TLV tags reported in a single CONFIG.response list.
static constexpr unsigned MAX_NOF_REPORTED_TLVS = 16;

/// List of TLV tags reported in a CONFIG.response message.
using reported_tlv_list = static_vector<uint16_t, MAX_NOF_REPORTED_TLVS>;

/// Param request message.
struct param_request {};

/// Param response message.
struct param_response {
  error_code_id error_code;
  /// \brief Capabilities the PHY reports.
  ///
  /// Present when the PHY is in the idle or configured state, as per SCF-222 Table 2.1.1.1-1. Empty when the PHY
  /// reports an error, and when the PHY does not implement the capability exchange.
  std::optional<phy_capabilities> caps;
};

/// \brief Config request message.
///
/// Carries the fields that the configuration changes. A configuration of an idle PHY must carry the cell
/// configuration. A reconfiguration of a running PHY carries only the fields the running state admits, as per
/// SCF-222 Section 2.1.5.
struct config_request {
  /// Cell configuration. Mandatory while the PHY is idle.
  std::optional<cell_configuration> cell_cfg;
  /// \brief Whole precoding matrix table. Carried in TLV 0x104b.
  ///
  /// Establishes the static entries of the table, so it only applies while the cell is not running.
  std::optional<precoding_matrix_table> pm_table;
  /// \brief Individual precoding matrices. Carried in TLV 0x1044.
  ///
  /// Each entry addresses one index. A running cell only admits entries that address a dynamic index.
  static_vector<precoding_matrix_entry, MAX_NOF_PM_ENTRIES_PER_REQUEST> pm_entries;
  /// Slot where the configuration applies. Only set for a reconfiguration of a running PHY.
  std::optional<sfn_slot_activation> activation;
};

/// \brief Config response message, as per SCF-222 Table 3.3.2.2-1.
///
/// The four TLV lists are always present, and are empty when the configuration succeeds.
struct config_response {
  error_code_id error_code;
  /// Tags of the invalid or unsupported TLVs.
  reported_tlv_list invalid_or_unsupported_tlvs;
  /// Tags of the TLVs that may only be configured while the PHY is idle.
  reported_tlv_list idle_only_tlvs;
  /// Tags of the TLVs that may only be configured while the PHY is running.
  reported_tlv_list running_only_tlvs;
  /// Tags of the mandatory TLVs missing from the request.
  reported_tlv_list missing_tlvs;
};

/// Start request message.
struct start_request {};

/// Start response message.
struct start_response {};

/// Stop request message.
struct stop_request {};

/// Stop indication message.
struct stop_indication {};

} // namespace fapi
} // namespace ocudu
