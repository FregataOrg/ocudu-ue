// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Kernels of the Highway channel equalizer for Intel Sapphire Rapids.
///
/// The file selects the Highway target HWY_AVX3_SPR in place of the static target of the compiler options. The compiler
/// options have the generic baseline of the architecture, so the code that the linker keeps from this file runs on any
/// processor of the architecture.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

#include "hwy/detect_targets.h"

#undef HWY_TARGET
#define HWY_TARGET HWY_AVX3_SPR

#include "channel_equalizer_hwy_kernels.h"

ocudu::equalizer_hwy::target_kernels ocudu::equalizer_hwy::get_target_kernels_sapphirerapids()
{
  return N_AVX3_SPR::get_target_kernels();
}
