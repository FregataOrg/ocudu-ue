// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <sstream>
#include <string>
#include <vector>

namespace ocudu {
namespace app_services {

/// Returns the nonempty elements of \p input split on \p delimiter.
inline std::vector<std::string> string_parse_list(const std::string& input, char delimiter)
{
  std::stringstream        ss(input);
  std::vector<std::string> elements;

  while (ss.good()) {
    std::string substr;
    std::getline(ss, substr, delimiter);

    if (!substr.empty()) {
      elements.push_back(substr);
    }
  }
  return elements;
}

} // namespace app_services
} // namespace ocudu
