// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi_adaptor/precoding_codebook_mapper.h"
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/precoding_beamforming_composite.h"
#include <vector>

namespace ocudu {
namespace fapi_adaptor {

/// Precoding table and the offsets that address its entries.
struct generated_precoding_table {
  /// Precoding configurations, indexed by the precoding matrix index.
  std::vector<precoding_beamforming_composite> matrices;
  /// Codebook offsets that map a transmission onto a precoding matrix index.
  precoding_codebook_mapper_codebook_offset_configuration mapper_offsets;
};

/// \brief Generates the precoding table and the offsets that address it.
///
/// The codebook gives the precoding that the user equipment reports. The topology gives the antenna array that
/// transmits it. Both must describe the same number of antenna ports.
///
/// The table and the offsets are two halves of one agreement: an offset is only meaningful for the table generated
/// with it. Generating them together keeps the layer 2 and the physical layer from deriving the same table twice.
generated_precoding_table generate_precoding_table(const pmi_codebook_config& codebook_config,
                                                   antenna_topology           topology);

/// Returns the number of static entries that the codebook of the given port count enumerates.
unsigned get_nof_static_precoding_matrices(unsigned nof_ant_ports);

/// \brief Returns the number of precoding weights that a full codebook of the given port count needs.
///
/// Bounds the storage that a physical layer must provide to hold the precoding table of a cell with this many
/// antenna ports.
unsigned get_max_nof_precoding_weights(unsigned nof_ant_ports);

/// \brief Returns the PMI codebook that the given number of downlink antenna ports selects.
///
/// Reports a fatal error if no codebook is defined for the number of ports.
pmi_codebook_config get_pmi_codebook_config(unsigned nof_ant_ports);

} // namespace fapi_adaptor
} // namespace ocudu
