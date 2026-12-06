// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ue/support/ue_version.h"
#include "ocudu/support/versioning/build_info.h"
#include "ocudu/support/versioning/version.h"
#include "fmt/format.h"

namespace ocudu::oue {

const char* get_ue_app_name()
{
  return "OCUDU UE";
}

std::string get_ue_version_string()
{
  return fmt::format("{} {} ({}, {})", get_ue_app_name(), get_version(), get_build_hash(), get_build_mode());
}

} // namespace ocudu::oue
