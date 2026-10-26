// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <cstdint>

namespace ocudu {

/// \brief RBG size configuration for PDSCH and PUSCH resource allocation type 0.
/// \remark See TS 38.331, "rbg-Size".
enum class rbg_size : uint8_t { config1, config2 };

} // namespace ocudu
