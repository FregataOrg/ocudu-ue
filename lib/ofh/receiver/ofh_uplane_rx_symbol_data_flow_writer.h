// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "../support/uplink_context_repository.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ofh/ofh_eaxc.h"

namespace ocudu {
namespace ofh {

struct uplane_message_decoder_results;

/// \brief Open Fronthaul User-Plane uplink received symbol data flow writer.
///
/// Writes IQ data received in an Open Fronthaul message to the corresponding resource grid.
class uplane_rx_symbol_data_flow_writer
{
public:
  uplane_rx_symbol_data_flow_writer(unsigned                                   nof_ul_eaxcs_,
                                    unsigned                                   sector_id_,
                                    ocudulog::basic_logger&                    logger_,
                                    std::shared_ptr<uplink_context_repository> ul_context_repo_) :
    nof_ul_eaxcs(nof_ul_eaxcs_),
    sector_id(sector_id_),
    logger(logger_),
    ul_context_repo(std::move(ul_context_repo_))
  {
    ocudu_assert(nof_ul_eaxcs > 0, "Invalid number of uplink eAxCs");
    ocudu_assert(ul_context_repo, "Invalid uplink context repository");
  }

  /// Writes the given decoder results in the resource grid port with the given index in the uplink eAxC list.
  /// Returns true on success, otherwise false.
  bool write_to_resource_grid(eaxc_id_t eaxc, eaxc_index_t eaxc_index, const uplane_message_decoder_results& results);

private:
  const unsigned nof_ul_eaxcs;
  const unsigned                                        sector_id;
  ocudulog::basic_logger&                               logger;
  std::shared_ptr<uplink_context_repository>            ul_context_repo;
};

} // namespace ofh
} // namespace ocudu
