// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <string>

namespace ocudu::oue {

/// Returns the name of the UE application.
const char* get_ue_app_name();

/// Returns the UE version string: application name, OCUDU version, build hash and build mode.
std::string get_ue_version_string();

} // namespace ocudu::oue
