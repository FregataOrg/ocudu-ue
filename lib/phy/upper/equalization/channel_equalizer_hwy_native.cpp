// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Kernels of the Highway channel equalizer for the native target, the static target of the project compiler
/// options.
///
/// The file does not compile any kernels. It returns the kernels of the source file that compiles the native target, or
/// of the best one that the native target supports.
///
/// \note Disclaimer: this file was vibe-coded with Claude Code, the agentic coding tool from Anthropic, using the
/// Claude Opus 5.5 model (claude-opus-5-5).

// Highway selects the ZEN4 target only on request, so that Intel processors do not use it.
#if (defined(__znver4__) || defined(__znver5__)) && !defined(HWY_WANT_AVX3_ZEN4)
#define HWY_WANT_AVX3_ZEN4
#endif

#include "channel_equalizer_hwy_params.h"
#include "hwy/detect_targets.h"

ocudu::equalizer_hwy::target_kernels ocudu::equalizer_hwy::get_target_kernels_native()
{
#if HWY_ARCH_X86 && (HWY_STATIC_TARGET == HWY_AVX3_SPR)
  return get_target_kernels_sapphirerapids();
#elif HWY_ARCH_X86 && (HWY_STATIC_TARGET == HWY_AVX3_ZEN4)
  return get_target_kernels_znver4();
#elif HWY_ARCH_X86 && (HWY_STATIC_TARGET <= HWY_AVX3)
  return get_target_kernels_avx512();
#elif HWY_ARCH_X86 && (HWY_STATIC_TARGET == HWY_AVX2)
  return get_target_kernels_avx2();
#elif HWY_ARCH_ARM_A64
  return get_target_kernels_neon();
#else
  return {};
#endif
}
