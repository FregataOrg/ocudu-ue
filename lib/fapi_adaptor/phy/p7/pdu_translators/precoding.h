// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/fapi/p7/messages/tx_precoding_and_beamforming_pdu.h"
#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/precoding_beamforming_composite.h"

namespace ocudu {
namespace fapi_adaptor {

/// \brief Returns the precoding configuration of the given transmission precoding and beamforming PDU.
///
/// The PDU holds the MIMO precoding matrix, either as an index into the repository or as the weights themselves, and
/// the beams that carry its ports. An empty beam list selects the antenna ports.
inline precoding_beamforming_composite get_precoding_config(const fapi::tx_precoding_and_beamforming_pdu& pdu,
                                                            const precoding_codebook_repository&          pm_repo)
{
  const fapi::tx_precoding_and_beamforming_pdu::prgs_info& prg = pdu.prg;

  ocudu_assert(!std::holds_alternative<std::monostate>(prg.precoding), "The PRG precoding is not set.");

  const auto*             index = std::get_if<fapi::precoding_matrix_index>(&prg.precoding);
  precoding_weight_matrix mimo  = (index != nullptr)
                                      ? pm_repo.get_precoding_matrix(*index)
                                      : precoding_weight_matrix(std::get<fapi::prg_precoding_weights>(prg.precoding));

  if (prg.beams.empty()) {
    return {std::move(mimo), get_default_beam_list(mimo.get_nof_ports())};
  }

  return {std::move(mimo), prg.beams};
}

} // namespace fapi_adaptor
} // namespace ocudu
