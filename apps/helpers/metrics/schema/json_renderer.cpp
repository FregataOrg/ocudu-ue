// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "json_renderer.h"
#include "helpers.h"
#include "fmt/format.h"

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

/// Converts an extracted value into its JSON representation.
static nlohmann::json to_json_value(const metric_value& value)
{
  if (const auto* v = std::get_if<uint64_t>(&value)) {
    return *v;
  }
  if (const auto* v = std::get_if<int64_t>(&value)) {
    return *v;
  }
  if (const auto* v = std::get_if<double>(&value)) {
    return validate_fp_value(*v);
  }
  if (const auto* v = std::get_if<bool>(&value)) {
    return *v;
  }
  if (const auto* v = std::get_if<std::string_view>(&value)) {
    return std::string(*v);
  }
  if (const auto* v = std::get_if<slot_point>(&value)) {
    return fmt::format("{}", *v);
  }
  return nullptr;
}

/// Converts a value the metric does not have into its JSON representation, following the field policy.
static bool write_absent(nlohmann::json& json, const field_descriptor& field)
{
  switch (field.get_absent_policy()) {
    case absent_policy::omit:
      return false;
    case absent_policy::zero:
      json[std::string(field.get_name())] = 0;
      return true;
    case absent_policy::sentinel:
      json[std::string(field.get_name())] = field.get_sentinel();
      return true;
    default:
      break;
  }
  json[std::string(field.get_name())] = nullptr;
  return true;
}

static void write_field(nlohmann::json& json, const field_descriptor& field, const void* obj)
{
  if (field.holds_array()) {
    nlohmann::json array_json = nlohmann::json::array();
    field.read_array(obj, &array_json, [](void* raw_ctx, const metric_value& elem) {
      static_cast<nlohmann::json*>(raw_ctx)->push_back(to_json_value(elem));
    });
    // An empty sequence counts as having no value, so the field policy decides whether to report it.
    if (array_json.empty() && field.get_absent_policy() == absent_policy::omit) {
      return;
    }
    json[std::string(field.get_name())] = std::move(array_json);
    return;
  }

  metric_value value;
  field.read(obj, value);
  if (std::holds_alternative<std::monostate>(value)) {
    write_absent(json, field);
    return;
  }
  json[std::string(field.get_name())] = to_json_value(value);
}

static nlohmann::json render_object(const schema_node& node, const void* obj)
{
  nlohmann::json json = nlohmann::json::object();

  for (const auto& field : node.get_fields()) {
    write_field(json, field, obj);
  }

  for (const auto& child : node.get_children()) {
    if (!child.is_reported_by(obj)) {
      continue;
    }

    const bool     is_array   = child.get_cardinality() == cardinality::array;
    nlohmann::json child_json = is_array ? nlohmann::json::array() : nlohmann::json::object();

    struct child_context {
      nlohmann::json*    json;
      const schema_node* node;
      bool               is_array;
    } ctx{&child_json, child.get_node(), is_array};

    child.for_each_child(obj, &ctx, [](void* raw_ctx, const void* elem) {
      auto& cc = *static_cast<child_context*>(raw_ctx);
      if (cc.is_array) {
        cc.json->push_back(render_object(*cc.node, elem));
        return;
      }
      *cc.json = render_object(*cc.node, elem);
    });

    // An empty sequence counts as having no value, so a child that may be absent at runtime is dropped.
    if (is_array && child_json.empty() && child.get_presence() == presence_kind::runtime) {
      continue;
    }

    json[std::string(child.get_name())] = std::move(child_json);
  }

  return json;
}

nlohmann::json metrics_schema::render_json(const schema_node& node, const void* obj)
{
  return render_object(node, obj);
}
