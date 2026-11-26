// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

// Definition used when the build has no CUDA support. It always returns nullptr, so the lower PHY
// calls create_cuda_puxch_baseband_demodulator_accelerator() unconditionally and checks the result,
// instead of guarding the call with #ifdef.

#include "puxch_baseband_demodulator_accelerator.h"

using namespace ocudu;

bool ocudu::is_cuda_puxch_baseband_demodulator_accelerator_available()
{
  return false;
}

std::unique_ptr<puxch_baseband_demodulator_accelerator>
ocudu::create_cuda_puxch_baseband_demodulator_accelerator(const puxch_baseband_demodulator_accelerator_config& config)
{
  (void)config;
  return nullptr;
}
