// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

namespace ocudu {

/// \brief Capabilities of the physical layer that serves a cell.
///
/// The physical layer reports them while the cell is configured, and the MAC reads them afterwards. The MAC declares
/// the subset it needs here, and the layer that talks to the physical layer fills it in, so that the MAC depends on
/// no interface of the physical layer.
///
/// \remark The capabilities are runtime data, not configuration. They never appear in the cell configuration, so
/// reporting one more of them does not change what an operator configures.
struct phy_cell_capabilities {
  /// Maximum number of downlink spatial streams per slot.
  unsigned max_nof_dl_spatial_streams = 1;
  /// Maximum number of uplink spatial streams per slot.
  unsigned max_nof_ul_spatial_streams = 1;
  /// Maximum number of layers of a PDSCH transmission.
  unsigned max_nof_pdsch_mimo_layers = 1;
  /// Maximum number of user equipments that share the downlink resources of a slot.
  unsigned max_nof_mu_mimo_users = 1;
  /// Maximum number of PDSCH layers across the user equipments that share the same resources.
  unsigned max_nof_mu_mimo_layers_pdsch = 0;
  /// Number of precoding weights that the physical layer stores.
  unsigned nof_precoding_weights = 0;
  /// Number of beam weights that the physical layer stores.
  unsigned nof_beam_weights = 0;
  /// Set if the radio unit applies the beamforming weights.
  bool beamforming_in_radio_unit = false;
};

} // namespace ocudu
