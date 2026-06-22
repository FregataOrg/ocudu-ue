// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "config_builder.h"
#include <string>

namespace ocudu {
namespace config {

/// Configuration-reference (YAML-with-comments) emitter options.
struct config_reference_options {
  /// Header comment lines emitted at the top of the document (each line will
  /// be prefixed with "# "). Optional.
  std::vector<std::string> header_lines;
  /// Indent width per nesting level, in spaces. The srsRAN reference uses 2.
  int indent_width = 2;
  /// Number of spaces between the end of the longest YAML value at a given
  /// nesting level and the start of the trailing "#" comment column. Per-
  /// group alignment: the column is recomputed for each parent so deeply
  /// nested groups don't drag short top-level lines out.
  int comment_gap = 1;
};

/// Walks the metadata tree and emits a YAML-with-comments configuration
/// reference in the style of https://docs.srsran.com/.../config_ref.html.
/// Each leaf gets a trailing "# Required|Optional <TYPE> [(default)]. <desc>.
/// <constraint>" comment; each group gets a header comment with its name.
std::string emit_config_reference(const schema_node& root, const config_reference_options& opts = {});

} // namespace config
} // namespace ocudu
