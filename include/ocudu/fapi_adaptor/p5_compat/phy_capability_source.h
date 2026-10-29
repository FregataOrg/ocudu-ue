// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p5/phy_capabilities.h"
#include "ocudu/fapi_adaptor/precoding_codebook_generator.h"
#include "ocudu/ran/antenna_topology.h"

namespace ocudu {
namespace fapi_adaptor {

/// Inputs from which the adaptor derives the capabilities of a physical layer that does not report them.
struct synthesized_capabilities_config {
  /// Downlink antenna topology of the cell.
  antenna_topology dl_topology;
  /// Number of uplink antenna ports of the cell.
  unsigned nof_ul_ports;
};

/// \brief Derives the capabilities of a physical layer serving the given cell.
///
/// Stands in for a PARAM.response that the physical layer does not produce. The values are an assertion about the
/// physical layer rather than a measurement of it: they state what a physical layer must support to serve a cell
/// with this antenna configuration.
fapi::phy_capabilities synthesize_phy_capabilities(const synthesized_capabilities_config& config);

} // namespace fapi_adaptor
} // namespace ocudu
