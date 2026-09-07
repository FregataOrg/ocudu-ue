// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "metric_schema.h"
#include "ocudu/adt/span.h"
#include <string>

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// \brief Version of the metrics schema that parsers cannot recover from automatically.
///
/// Bump only when a change breaks a parser written against the previous schema.
constexpr unsigned schema_major = 1;

/// \brief A metrics domain and where it is reported.
///
/// The mount carries what a child edge carries for a nested node: the path and why the domain may be
/// missing from the output.
struct schema_root {
  /// Path the root node of this domain appears at in the metrics tree.
  std::string_view   mount_path;
  const schema_node* node;
  presence_kind      presence = presence_kind::always;
  /// Config option path or variant alternative qualifying \c presence.
  std::string_view presence_arg = {};
};

/// Returns the fingerprint of the schema formed by \c roots.
std::string compute_schema_hash(span<const schema_root> roots);

/// Returns the YAML description of the schema formed by \c roots.
std::string dump_schema_yaml(span<const schema_root> roots);

/// Returns every metrics domain compiled into this binary.
span<const schema_root> get_schema_roots();

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
