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

/// \brief Splits \p input on \p delimiter into \p elements, dropping the empty ones.
///
/// Serves both ends of the command line: a line holds commands separated by ';', and a command
/// holds arguments separated by ' '. Dropping the empty elements is what makes a run of separators
/// count as one.
inline void string_parse_list(const std::string& input, char delimiter, std::vector<std::string>& elements)
{
  std::stringstream ss(input);

  // Removes all possible elements of the list.
  elements.clear();

  while (ss.good()) {
    std::string substr;
    std::getline(ss, substr, delimiter);

    if (!substr.empty()) {
      elements.push_back(substr);
    }
  }
}

} // namespace app_services
} // namespace ocudu
