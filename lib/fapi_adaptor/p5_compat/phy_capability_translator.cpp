// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/p5_compat/phy_capability_translator.h"

using namespace ocudu;
using namespace fapi_adaptor;

phy_cell_capabilities ocudu::fapi_adaptor::to_phy_cell_capabilities(const fapi::phy_capabilities& caps)
{
  phy_cell_capabilities out;

  out.max_nof_dl_spatial_streams   = caps.spatial_multiplexing.max_num_dl_spatial_streams;
  out.max_nof_ul_spatial_streams   = caps.spatial_multiplexing.max_num_ul_spatial_streams;
  out.max_nof_pdsch_mimo_layers    = caps.pdsch.max_number_mimo_layers;
  out.max_nof_mu_mimo_users        = caps.pdsch.max_mu_mimo_users;
  out.max_nof_mu_mimo_layers_pdsch = caps.spatial_multiplexing.max_num_mu_mimo_layers_pdsch;
  out.nof_precoding_weights        = caps.precoding_and_beamforming.num_precoding_weights;
  out.nof_beam_weights             = caps.precoding_and_beamforming.num_beam_weights;
  out.beamforming_in_radio_unit =
      caps.spatial_multiplexing.dl_mux_options.supports(fapi::dl_spatial_mux_option::beamforming_in_oru);

  return out;
}
