// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/helpers/metrics/schema/json_renderer.h"
#include "apps/helpers/metrics/schema/log_renderer.h"
#include "apps/helpers/metrics/schema/schema_registry.h"
#include "conformance_metrics.h"
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <sstream>

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

namespace {

std::string artifact_path(std::string_view name)
{
  return std::string(ARTIFACTS_DIR) + "/" + std::string(name);
}

std::string read_artifact(std::string_view name)
{
  std::ifstream file(artifact_path(name));
  if (!file.is_open()) {
    return {};
  }
  std::stringstream stream;
  stream << file.rdbuf();
  return stream.str();
}

void write_artifact(std::string_view name, const std::string& content)
{
  std::ofstream file(artifact_path(name));
  file << content;
}

bool updating_artifacts()
{
  const char* value = std::getenv("OCUDU_UPDATE_METRICS_ARTIFACTS");
  return value != nullptr && std::string_view(value) == "1";
}

/// \brief Compares freshly rendered output against the checked-in artifact.
///
/// Regenerate the artifacts with OCUDU_UPDATE_METRICS_ARTIFACTS=1 and review the resulting diff: it is
/// the change every out-of-tree metrics parser will see.
void expect_matches_artifact(std::string_view name, const std::string& rendered)
{
  if (updating_artifacts()) {
    write_artifact(name, rendered);
    return;
  }
  EXPECT_EQ(rendered, read_artifact(name)) << "rendered output differs from " << name;
}

std::string join_lines(const std::vector<std::string>& lines)
{
  std::string out;
  for (const auto& line : lines) {
    out += line;
    out += '\n';
  }
  return out;
}

} // namespace

TEST(metrics_schema_conformance, log_rendering_matches_artifact)
{
  const conformance_metrics metrics = make_conformance_metrics();

  expect_matches_artifact("conformance.log", join_lines(render_log(conformance_schema(), metrics)));
}

TEST(metrics_schema_conformance, json_rendering_matches_artifact)
{
  const conformance_metrics metrics = make_conformance_metrics();

  expect_matches_artifact("conformance.json", render_json(conformance_schema(), metrics).dump(2) + "\n");
}

TEST(metrics_schema_conformance, schema_matches_artifact)
{
  const std::array<schema_root, 1> roots = {schema_root{"conformance", &conformance_schema()}};

  expect_matches_artifact("conformance_schema.yml", dump_schema_yaml(roots));
}

TEST(metrics_schema, shipped_schema_dumps_a_complete_document)
{
  const std::string yaml = dump_schema_yaml(get_schema_roots());

  // The schema is not checked in: it is obtained from the binary with --dump-metrics-schema. This only
  // verifies the dump is well formed and reproducible.
  ASSERT_NE(yaml.find("schema_major: "), std::string::npos);
  ASSERT_NE(yaml.find("schema_hash: "), std::string::npos);
  ASSERT_NE(yaml.find("\nnodes:\n"), std::string::npos);
  ASSERT_EQ(yaml, dump_schema_yaml(get_schema_roots()));
}

TEST(metrics_schema, hash_changes_with_the_schema)
{
  const std::array<schema_root, 1> conformance = {schema_root{"conformance", &conformance_schema()}};
  const std::string                first       = compute_schema_hash(conformance);

  ASSERT_EQ(first.size(), 12U);
  ASSERT_EQ(first, compute_schema_hash(conformance));
  ASSERT_NE(first, compute_schema_hash(get_schema_roots()));
}
