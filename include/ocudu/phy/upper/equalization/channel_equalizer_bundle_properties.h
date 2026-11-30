// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ran/resource_block.h"

namespace ocudu {

/// Bundle size, in PRBs, to use if the channel equalizer works per PRB bundle.
static constexpr unsigned EQUALIZER_BUNDLE_PRB_SIZE = 1;

/// Number of subcarriers per PRB bundle.
static constexpr unsigned EQUALIZER_NOF_SUBCARRIERS_PER_BUNDLE = EQUALIZER_BUNDLE_PRB_SIZE * NOF_SUBCARRIERS_PER_RB;

} // namespace ocudu
