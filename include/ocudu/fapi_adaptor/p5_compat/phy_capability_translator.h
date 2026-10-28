// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p5/phy_capabilities.h"
#include "ocudu/mac/phy_cell_capabilities.h"

namespace ocudu {
namespace fapi_adaptor {

/// Translates the capabilities of a PARAM.response into the form the MAC declares.
phy_cell_capabilities to_phy_cell_capabilities(const fapi::phy_capabilities& caps);

} // namespace fapi_adaptor
} // namespace ocudu
