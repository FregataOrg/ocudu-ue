// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

// Definition used when the build has no CUDA support. It always returns nullptr, so the factory
// calls create_cuda_ofdm_prach_demodulator() unconditionally and checks the result, instead of
// guarding the call with #ifdef.

#include "ofdm_prach_demodulator_cuda.h"

using namespace ocudu;

bool ocudu::is_cuda_ofdm_prach_demodulator_available()
{
  return false;
}

std::unique_ptr<ofdm_prach_demodulator>
ocudu::create_cuda_ofdm_prach_demodulator(sampling_rate srate, std::unique_ptr<ofdm_prach_demodulator> fallback)
{
  (void)srate;
  (void)fallback;
  return nullptr;
}
