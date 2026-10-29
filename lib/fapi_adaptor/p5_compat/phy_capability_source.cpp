// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/p5_compat/phy_capability_source.h"
#include "ocudu/ran/precoding/precoding_constants.h"

using namespace ocudu;
using namespace fapi_adaptor;

namespace {

/// \brief Number of precoding matrices a cell holds beyond the static codebook.
///
/// Bounds how many reported matrices can be live at once, for the codebooks that only exist once a user equipment
/// reports them.
constexpr unsigned NOF_DYNAMIC_PRECODING_MATRICES = 64;

} // namespace

fapi::phy_capabilities ocudu::fapi_adaptor::synthesize_phy_capabilities(const synthesized_capabilities_config& config)
{
  const antenna_topology topology  = config.dl_topology;
  const unsigned         nof_ports = get_total_nof_ports(topology);
  const bool             beamforms = has_beam_grid(topology);

  fapi::phy_capabilities caps;

  caps.carrier.max_num_tx_ant = static_cast<uint16_t>(nof_ports);
  caps.carrier.max_num_rx_ant = static_cast<uint16_t>(config.nof_ul_ports);

  // A transmission maps at most one layer per antenna port.
  caps.pdsch.max_number_mimo_layers = static_cast<uint8_t>(std::min(nof_ports, precoding_constants::MAX_NOF_LAYERS));
  // Co-scheduling two user equipments on the same resources is not implemented.
  caps.pdsch.max_mu_mimo_users = 1;

  // A topology with a beam grid carries one spatial stream per beam port. One without carries one per antenna port,
  // as per SCF-222 Table 2.2.7.3-1.
  caps.spatial_multiplexing.max_num_dl_spatial_streams =
      static_cast<uint16_t>(beamforms ? get_total_nof_beams(topology) : nof_ports);
  caps.spatial_multiplexing.max_num_ul_spatial_streams   = static_cast<uint16_t>(config.nof_ul_ports);
  caps.spatial_multiplexing.max_num_mu_mimo_layers_pdsch = 0;
  caps.spatial_multiplexing.dl_mux_options.set(fapi::dl_spatial_mux_option::semi_static_precoding_in_l1);
  if (beamforms) {
    caps.spatial_multiplexing.dl_mux_options.set(fapi::dl_spatial_mux_option::beamforming_in_oru);
  }

  caps.precoding_and_beamforming.num_precoding_weights = get_max_nof_precoding_weights(nof_ports);
  caps.precoding_and_beamforming.num_beam_weights =
      beamforms ? static_cast<uint32_t>(get_total_nof_beams(topology)) * nof_ports : 0;
  caps.precoding_and_beamforming.scope_of_beam_ids = static_cast<uint16_t>(fapi::beam_id_scope::local_lookup);
  caps.precoding_and_beamforming.num_precoding_matrices =
      get_nof_static_precoding_matrices(nof_ports) + NOF_DYNAMIC_PRECODING_MATRICES;

  return caps;
}
