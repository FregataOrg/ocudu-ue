// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/ue/support/ue_version.h"
#include "fmt/core.h"

int main()
{
  fmt::print("{}\n", ocudu::oue::get_ue_version_string());
  return 0;
}
