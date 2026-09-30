// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/mac/mac_cell_result.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/csi_report/csi_report_data.h"
#include <vector>

namespace ocudu {

/// MAC PDSCH precoding information.
struct mac_pdsch_precoding_info {
  /// \brief CSI-RS report.
  ///
  /// This field is empty for omnidirectional precoding.
  std::optional<precoding_matrix_indicator> report;
};

struct mac_pdcch_precoding_info {};
struct mac_ssb_precoding_info {};
struct mac_csi_rs_precoding_info {};
struct mac_prs_precoding_info {};

namespace fapi_adaptor {

/// Codebook offset configuration of the precoding codebook mapper.
struct precoding_codebook_mapper_codebook_offset_configuration {
  /// Codebook offset for the omnidirectional PDSCH.
  unsigned pdsch_omni_offset;
  /// Codebook offsets for SSB. Each entry represents a layer.
  std::vector<unsigned> ssb_codebook_offsets;
  /// Codebook offsets for PDSCH. Each entry represents a layer.
  std::vector<unsigned> pdsch_codebook_offsets;
  /// Codebook offsets for PDCCH. Each entry represents a layer.
  std::vector<unsigned> pdcch_codebook_offsets;
  /// Codebook offsets for CSI-RS. Each entry represents a layer.
  std::vector<unsigned> csi_rs_codebook_offsets;
  /// Codebook offsets for DL-PRS. Each entry represents a layer.
  std::vector<unsigned> prs_codebook_offsets;
  /// Antenna topology that transmits the precoding.
  antenna_topology topology;
};

/// \brief Precoding codebook mapper.
///
/// Maps the given arguments to a precoding matrix index, and gives the beams that carry the ports of the matrix that
/// the index selects. The index and the beams travel together in the transmission precoding and beamforming PDU.
class precoding_codebook_mapper
{
public:
  precoding_codebook_mapper(unsigned                                                       sector_id_,
                            const precoding_codebook_mapper_codebook_offset_configuration& config,
                            antenna_topology                                               topology_);

  /// Maps the given MAC precoding information into a precoding matrix index.
  unsigned map(const mac_pdsch_precoding_info& precoding_info, unsigned nof_layers) const;

  /// Maps the given MAC precoding information into a precoding matrix index.
  unsigned map(const mac_pdcch_precoding_info& precoding_info) const;

  /// Maps the given MAC precoding information into a precoding matrix index.
  unsigned map(const mac_csi_rs_precoding_info& precoding_info) const;

  /// Maps the given MAC precoding information into a precoding matrix index.
  unsigned map(const mac_ssb_precoding_info& precoding_info) const;

  /// Maps the given MAC precoding information into a precoding matrix index.
  unsigned map(const mac_prs_precoding_info& precoding_info) const;

  /// \brief Returns the beams that carry the ports of the precoding matrix that \ref map selects.
  ///
  /// An empty list selects the antenna ports, which is the case of a topology that defines no beam grid.
  precoding_beam_list get_beams(const mac_pdsch_precoding_info& precoding_info, unsigned nof_layers) const;

  /// \brief Returns true if the transmission sends the beams next to the precoding.
  ///
  /// A topology with a beam grid transmits the MIMO precoding matrix and the beams that carry its ports. Otherwise the
  /// precoding holds the beamforming as well, and the transmission uses the antenna ports.
  bool sends_beams() const { return has_beam_grid(topology); }

  /// Returns the antenna topology whose beam grid numbers the beams that \ref get_beams returns.
  antenna_topology get_topology() const { return topology; }

private:
  /// Sector identifier;
  const unsigned sector_id;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Codebook offset for the omnidirectional PDSCH.
  unsigned pdsch_omni_offset;
  /// Codebook offsets for SSB. Each entry represents a layer.
  std::vector<unsigned> ssb_codebook_offsets;
  /// Codebook offsets for PDSCH. Each entry represents a layer.
  std::vector<unsigned> pdsch_codebook_offsets;
  /// Codebook offsets for PDCCH. Each entry represents a layer.
  std::vector<unsigned> pdcch_codebook_offsets;
  /// Codebook offsets for CSI-RS. Each entry represents a layer.
  std::vector<unsigned> csi_rs_codebook_offsets;
  /// Codebook offsets for DL-PRS. Each entry represents a layer.
  std::vector<unsigned> prs_codebook_offsets;
  /// Antenna topology that transmits the precoding.
  antenna_topology topology;
};

} // namespace fapi_adaptor
} // namespace ocudu
