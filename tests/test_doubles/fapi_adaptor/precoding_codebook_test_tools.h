// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi_adaptor/precoding_codebook_generator.h"
#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include <memory>
#include <utility>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Builds the precoding codebook mapper and repository of a cell.
///
/// In the application the table travels to the physical layer in the CONFIG.request message and the repository is
/// filled in there. A test that exercises a translator in isolation has no P5 exchange, so it builds both halves
/// from one table here.
inline std::pair<std::unique_ptr<precoding_codebook_mapper>, std::unique_ptr<precoding_codebook_repository>>
make_precoding_codebooks(const pmi_codebook_config& codebook_config, antenna_topology topology, unsigned sector_id)
{
  generated_precoding_table table = generate_precoding_table(codebook_config, topology);

  return {std::make_unique<precoding_codebook_mapper>(sector_id, table.mapper_offsets),
          std::make_unique<precoding_codebook_repository>(std::move(table.matrices))};
}

} // namespace fapi_adaptor
} // namespace ocudu
