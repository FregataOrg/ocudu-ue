// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief LdpcBasegraph 1 forward declarations.
/// \note Data is defined in ldpc_basegraph_1.cpp

#pragma once

#include <cstdint>
#include <vector>

namespace ldpcrt {

// Forward declaration of ldpc_base_graph type
using ldpc_base_graph = std::vector<std::vector<std::vector<int32_t>>>;

/// Returns the LDPC base graph 1
const ldpc_base_graph& H_BG1();

} // namespace ldpcrt
