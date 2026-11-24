// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/lower/modulation/ofdm_prach_demodulator.h"
#include "ocudu/phy/lower/sampling_rate.h"
#include <memory>

namespace ocudu {

/// Returns true if the build and the device can run a PRACH demodulator backed by CUDA.
bool is_cuda_ofdm_prach_demodulator_available();

/// \brief Creates a PRACH demodulator that transforms the preambles on the GPU.
///
/// \param[in] srate    Sampling rate of the baseband samples.
/// \param[in] fallback Demodulator the occasions the GPU refuses are demodulated with.
/// \return A demodulator, or nullptr when the build has no CUDA support and when no device is
///         available.
std::unique_ptr<ofdm_prach_demodulator>
create_cuda_ofdm_prach_demodulator(sampling_rate srate, std::unique_ptr<ofdm_prach_demodulator> fallback);

} // namespace ocudu
