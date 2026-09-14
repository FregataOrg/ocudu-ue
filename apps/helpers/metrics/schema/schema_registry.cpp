// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "schema_registry.h"
#include "du_high/mac_schema.h"
#include "du_high/scheduler_schema.h"
#include "fmt/format.h"
#include <vector>

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

namespace {

/// A node paired with everything the edge it was reached through decides.
struct located_node {
  std::string        path;
  const schema_node* node;
  cardinality        card;
  presence_kind      presence;
  std::string_view   presence_arg;
};

} // namespace

/// Appends \c node and its descendants to \c out, parents first, composing each dotted path.
static void collect(const std::string&         path,
                    const schema_node&         node,
                    cardinality                card,
                    presence_kind              presence,
                    std::string_view           presence_arg,
                    std::vector<located_node>& out)
{
  out.push_back({path, &node, card, presence, presence_arg});
  for (const auto& child : node.get_children()) {
    collect(fmt::format("{}.{}", path, child.get_name()),
            *child.get_node(),
            child.get_cardinality(),
            child.get_presence(),
            child.get_presence_arg(),
            out);
  }
}

static std::vector<located_node> collect_all(span<const schema_root> roots)
{
  std::vector<located_node> out;
  for (const auto& root : roots) {
    collect(std::string(root.mount_path), *root.node, cardinality::single, root.presence, root.presence_arg, out);
  }
  return out;
}

static std::string to_presence_string(const located_node& located);

static void hash_append(uint64_t& hash, std::string_view text)
{
  for (char c : text) {
    hash ^= static_cast<unsigned char>(c);
    hash *= 0x100000001b3ULL;
  }
  hash ^= '|';
  hash *= 0x100000001b3ULL;
}

std::string metrics_schema::compute_schema_hash(span<const schema_root> roots)
{
  uint64_t hash = 0xcbf29ce484222325ULL;

  for (const auto& located : collect_all(roots)) {
    hash_append(hash, located.path);
    hash_append(hash, located.node->get_struct_name());
    hash_append(hash, located.card == cardinality::array ? "array" : "single");
    hash_append(hash, to_presence_string(located));

    for (const auto& field : located.node->get_fields()) {
      hash_append(hash, field.get_name());
      hash_append(hash, field.get_source());
      hash_append(hash, to_string(field.get_kind()));
      hash_append(hash, to_string(field.get_unit()));
      hash_append(hash, to_string(field.get_display()));
      // A change of precision changes the rendered value, so it has to reach the fingerprint. Only
      // fixed point metrics carry a meaningful one.
      if (field.get_display() == display_format::fixed) {
        hash_append(hash, fmt::format("{}", field.get_precision()));
      }
      hash_append(hash, to_string(field.get_absent_policy()));
    }
  }

  return fmt::format("{:012x}", hash & 0xffffffffffffULL);
}

/// Returns the schema representation of the presence a node was reached with.
static std::string to_presence_string(const located_node& located)
{
  switch (located.presence) {
    case presence_kind::config:
      return fmt::format("config({})", located.presence_arg);
    case presence_kind::variant:
      return fmt::format("variant({})", located.presence_arg);
    case presence_kind::runtime:
      return "runtime";
    default:
      break;
  }
  return "always";
}

static void dump_node(fmt::memory_buffer& buffer, const located_node& located)
{
  const schema_node& node = *located.node;
  const cardinality  card = located.card;

  fmt::format_to(std::back_inserter(buffer), "  {}:\n", located.path);
  fmt::format_to(std::back_inserter(buffer), "    struct: {}\n", node.get_struct_name());
  fmt::format_to(std::back_inserter(buffer), "    cardinality: {}\n", card == cardinality::array ? "array" : "single");
  fmt::format_to(std::back_inserter(buffer), "    presence: {}\n", to_presence_string(located));
  fmt::format_to(std::back_inserter(buffer), "    generated: {}\n", node.is_generated());

  if (node.get_log_emit() == log_emit::omitted) {
    fmt::format_to(std::back_inserter(buffer), "    log: {{ emit: omitted }}\n");
  } else if (node.get_log_emit() == log_emit::inlined) {
    fmt::format_to(std::back_inserter(buffer), "    log: {{ emit: inline }}\n");
  } else {
    fmt::format_to(std::back_inserter(buffer), "    log:\n");
    fmt::format_to(std::back_inserter(buffer), "      emit: line\n");
    fmt::format_to(std::back_inserter(buffer), "      prefix: \"{}\"\n", node.get_log_prefix());
    fmt::format_to(std::back_inserter(buffer), "      keys: [");
    bool first = true;
    for (const auto& field : node.get_fields()) {
      if (!field.belongs_to_log_prefix()) {
        continue;
      }
      fmt::format_to(std::back_inserter(buffer), "{}{}", first ? "" : ", ", field.get_name());
      first = false;
    }
    fmt::format_to(std::back_inserter(buffer), "]\n");
  }

  if (node.get_fields().empty()) {
    fmt::format_to(std::back_inserter(buffer), "    fields: {{}}\n");
    return;
  }

  fmt::format_to(std::back_inserter(buffer), "    fields:\n");
  for (const auto& field : node.get_fields()) {
    fmt::format_to(std::back_inserter(buffer), "      {}:\n", field.get_name());
    fmt::format_to(std::back_inserter(buffer), "        source: {}\n", field.get_source());
    fmt::format_to(std::back_inserter(buffer), "        type: {}\n", to_string(field.get_kind()));
    if (field.holds_array()) {
      fmt::format_to(std::back_inserter(buffer), "        array: true\n");
    }
    fmt::format_to(std::back_inserter(buffer), "        unit: {}\n", to_string(field.get_unit()));
    fmt::format_to(std::back_inserter(buffer), "        display: {}\n", to_string(field.get_display()));
    if (field.get_display() == display_format::fixed) {
      fmt::format_to(std::back_inserter(buffer), "        precision: {}\n", field.get_precision());
    }
    fmt::format_to(std::back_inserter(buffer), "        absent: {}\n", to_string(field.get_absent_policy()));
    if (field.get_absent_policy() == absent_policy::sentinel) {
      fmt::format_to(std::back_inserter(buffer), "        sentinel: {}\n", field.get_sentinel());
    }
    fmt::format_to(std::back_inserter(buffer), "        description: {}\n", field.get_description());
  }
}

std::string metrics_schema::dump_schema_yaml(span<const schema_root> roots)
{
  fmt::memory_buffer buffer;

  fmt::format_to(std::back_inserter(buffer), "schema_major: {}\n", schema_major);
  fmt::format_to(std::back_inserter(buffer), "schema_hash: {}\n", compute_schema_hash(roots));
  fmt::format_to(std::back_inserter(buffer), "nodes:\n");

  for (const auto& located : collect_all(roots)) {
    dump_node(buffer, located);
  }

  return std::string(buffer.data(), buffer.size());
}

span<const schema_root> metrics_schema::get_schema_roots()
{
  static const std::array<schema_root, 2> roots = {
      schema_root{"du.du_high.mac", &mac_dl_schema(), presence_kind::config, "metrics.layers.enable_mac"},
      schema_root{
          "du.du_high.mac.sched", &scheduler_schema(), presence_kind::config, "metrics.layers.enable_scheduler"}};
  return roots;
}
