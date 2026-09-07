// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "log_renderer.h"
#include "ocudu/support/engineering_notation.h"
#include "fmt/format.h"

using namespace ocudu;
using namespace app_helpers;
using namespace metrics_schema;

namespace {

/// Carries the sink the lines produced while walking a node are passed to.
struct log_context {
  void*              sink_ctx;
  line_sink          sink;
  fmt::memory_buffer buffer;
};

} // namespace

static double as_double(const metric_value& value)
{
  if (const auto* v = std::get_if<uint64_t>(&value)) {
    return static_cast<double>(*v);
  }
  if (const auto* v = std::get_if<int64_t>(&value)) {
    return static_cast<double>(*v);
  }
  if (const auto* v = std::get_if<double>(&value)) {
    return *v;
  }
  return 0.0;
}

static void write_value(fmt::memory_buffer& buffer, const metric_value& value, const field_descriptor& field)
{
  if (std::holds_alternative<std::monostate>(value)) {
    fmt::format_to(std::back_inserter(buffer), "n/a");
    return;
  }

  switch (field.get_display()) {
    case display_format::fixed:
      fmt::format_to(std::back_inserter(buffer), "{:.{}f}", as_double(value), field.get_precision());
      return;
    case display_format::eng_si:
      fmt::format_to(std::back_inserter(buffer),
                     "{}{}",
                     float_to_eng_string(static_cast<float>(as_double(value)), 2, false),
                     to_suffix(field.get_unit()));
      return;
    case display_format::hex:
      fmt::format_to(std::back_inserter(buffer), "0x{:x}", static_cast<uint64_t>(as_double(value)));
      return;
    case display_format::slot:
      fmt::format_to(std::back_inserter(buffer), "{}", std::get<slot_point>(value));
      return;
    case display_format::enumeration:
      fmt::format_to(std::back_inserter(buffer), "{}", std::get<std::string_view>(value));
      return;
    case display_format::boolean:
      fmt::format_to(std::back_inserter(buffer), "{}", std::get<bool>(value));
      return;
    default:
      break;
  }

  if (const auto* v = std::get_if<int64_t>(&value)) {
    fmt::format_to(std::back_inserter(buffer), "{}", *v);
    return;
  }
  fmt::format_to(std::back_inserter(buffer), "{}", static_cast<uint64_t>(as_double(value)));
}

static void write_field(fmt::memory_buffer& buffer, const field_descriptor& field, const void* obj)
{
  metric_value value;

  if (field.holds_array()) {
    fmt::format_to(std::back_inserter(buffer), "{}=[", field.get_name());
    struct array_context {
      fmt::memory_buffer*     buffer;
      const field_descriptor* field;
      bool                    first;
    } ctx{&buffer, &field, true};

    field.read_array(obj, &ctx, [](void* raw_ctx, const metric_value& elem) {
      auto& array_ctx = *static_cast<array_context*>(raw_ctx);
      if (!array_ctx.first) {
        fmt::format_to(std::back_inserter(*array_ctx.buffer), ", ");
      }
      array_ctx.first = false;
      write_value(*array_ctx.buffer, elem, *array_ctx.field);
    });
    fmt::format_to(std::back_inserter(buffer), "]");
    return;
  }

  field.read(obj, value);
  fmt::format_to(std::back_inserter(buffer), "{}=", field.get_name());
  write_value(buffer, value, field);
}

static void write_node(log_context& ctx, const schema_node& node, const void* obj);
static void write_line(log_context& ctx, const schema_node& node, const void* obj);
static void write_line_children(log_context& ctx, const schema_node& node, const void* obj);

/// Writes an inlined child into the line currently being built.
static void write_inline_child(log_context& ctx, const schema_child& child, const void* parent)
{
  const schema_node& node = *child.get_node();

  fmt::format_to(std::back_inserter(ctx.buffer), " {}=[", child.get_name());

  struct inline_context {
    log_context*       ctx;
    const schema_node* node;
    cardinality        card;
    bool               first;
  } inline_ctx{&ctx, &node, child.get_cardinality(), true};

  child.for_each_child(parent, &inline_ctx, [](void* raw_ctx, const void* elem) {
    auto& in = *static_cast<inline_context*>(raw_ctx);
    if (!in.first) {
      fmt::format_to(std::back_inserter(in.ctx->buffer), ", ");
    }
    const bool wrap = in.card == cardinality::array;
    if (wrap) {
      fmt::format_to(std::back_inserter(in.ctx->buffer), "{{");
    }
    bool first_field = true;
    for (const auto& field : in.node->get_fields()) {
      if (!first_field) {
        fmt::format_to(std::back_inserter(in.ctx->buffer), " ");
      }
      first_field = false;
      write_field(in.ctx->buffer, field, elem);
    }
    if (wrap) {
      fmt::format_to(std::back_inserter(in.ctx->buffer), "}}");
    }
    in.first = false;
  });

  fmt::format_to(std::back_inserter(ctx.buffer), "]");
}

/// Resolves the single object a flattened child describes.
static const void* resolve_flattened(const schema_child& child, const void* parent)
{
  const void* resolved = nullptr;
  child.for_each_child(parent, &resolved, [](void* ctx, const void* elem) { *static_cast<const void**>(ctx) = elem; });
  return resolved;
}

/// Writes the metrics of \c node and of its flattened children, keys first or last as \c keys asks.
static void write_fields(log_context& ctx, const schema_node& node, const void* obj, bool keys)
{
  for (const auto& field : node.get_fields()) {
    if (field.belongs_to_log_prefix() != keys) {
      continue;
    }
    fmt::format_to(std::back_inserter(ctx.buffer), " ");
    write_field(ctx.buffer, field, obj);
  }

  for (const auto& child : node.get_children()) {
    if (child.get_node()->get_log_emit() != log_emit::flattened || !child.is_reported_by(obj)) {
      continue;
    }
    if (const void* resolved = resolve_flattened(child, obj); resolved != nullptr) {
      write_fields(ctx, *child.get_node(), resolved, keys);
    }
  }
}

/// Writes one log line for a single object described by \c node.
static void write_line(log_context& ctx, const schema_node& node, const void* obj)
{
  ctx.buffer.clear();
  fmt::format_to(std::back_inserter(ctx.buffer), "{}", node.get_log_prefix());

  write_fields(ctx, node, obj, true);
  fmt::format_to(std::back_inserter(ctx.buffer), " metrics:");
  write_fields(ctx, node, obj, false);

  for (const auto& child : node.get_children()) {
    if (child.get_node()->get_log_emit() == log_emit::inlined && child.is_reported_by(obj)) {
      write_inline_child(ctx, child, obj);
    }
  }

  ctx.sink(ctx.sink_ctx, std::string_view(ctx.buffer.data(), ctx.buffer.size()));

  write_line_children(ctx, node, obj);
}

/// Writes the lines of every child of \c node that emits its own line.
static void write_line_children(log_context& ctx, const schema_node& node, const void* obj)
{
  for (const auto& child : node.get_children()) {
    if (child.get_node()->get_log_emit() != log_emit::line || !child.is_reported_by(obj)) {
      continue;
    }
    struct child_context {
      log_context*       ctx;
      const schema_node* node;
    } child_ctx{&ctx, child.get_node()};

    child.for_each_child(obj, &child_ctx, [](void* raw_ctx, const void* elem) {
      auto& cc = *static_cast<child_context*>(raw_ctx);
      write_line(*cc.ctx, *cc.node, elem);
    });
  }
}

static void write_node(log_context& ctx, const schema_node& node, const void* obj)
{
  if (node.get_log_emit() == log_emit::line) {
    write_line(ctx, node, obj);
    return;
  }

  // A node that emits no line of its own still forwards to the children that do.
  write_line_children(ctx, node, obj);
}

void metrics_schema::render_log(const schema_node& node, const void* obj, void* ctx, line_sink sink)
{
  log_context context;
  context.sink_ctx = ctx;
  context.sink     = sink;
  write_node(context, node, obj);
}

std::vector<std::string> metrics_schema::render_log(const schema_node& node, const void* obj)
{
  std::vector<std::string> lines;
  render_log(node, obj, &lines, [](void* ctx, std::string_view line) {
    static_cast<std::vector<std::string>*>(ctx)->emplace_back(line);
  });
  return lines;
}
