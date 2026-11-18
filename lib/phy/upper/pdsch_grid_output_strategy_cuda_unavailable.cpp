// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

// Definition used when the build has no CUDA support. It always returns nullptr, so callers can
// call create_cuda_pdsch_grid_output_strategy() unconditionally and check the result, instead of
// guarding the call with #ifdef.

#include "pdsch_grid_output_strategy.h"

using namespace ocudu;

std::unique_ptr<pdsch_grid_output_strategy>
ocudu::create_cuda_pdsch_grid_output_strategy(ocudulog::basic_logger& logger, const pdsch_grid_output_config& config)
{
  (void)logger;
  (void)config;
  return nullptr;
}
