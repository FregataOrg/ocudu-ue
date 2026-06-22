// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "config_reference_emitter.h"
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <algorithm>
#include <variant>

namespace ocudu {
namespace config {

namespace {

// ---------------------------------------------------------------------------
// Building blocks for the line list.
// ---------------------------------------------------------------------------

/// A line carries the YAML payload before the "#" plus the comment to append.
/// Comments are aligned within the same group: align_group identifies the
/// alignment scope (the parent group's start index in the line list).
struct line {
  std::string payload;        ///< text up to but not including the "#"
  std::string comment;        ///< text after "# " (no trailing newline)
  std::size_t align_group;    ///< index of the first line in this alignment scope
};

// ---------------------------------------------------------------------------
// Type tag (TEXT / UINT / INT / FLOAT / BOOLEAN).
// ---------------------------------------------------------------------------

std::string type_tag(const leaf_node& leaf)
{
  if (leaf.is_scalar_array) {
    return "TEXT"; // arrays in YAML render as a list; the entries follow
  }
  switch (leaf.type) {
    case scalar_type::boolean: return "BOOLEAN";
    case scalar_type::integer: return leaf.integer_signed ? "INT" : "UINT";
    case scalar_type::number:  return "FLOAT";
    case scalar_type::string:  return "TEXT";
  }
  return "TEXT";
}

// ---------------------------------------------------------------------------
// "Required" detection (rule a + b).
//   a: option_handle::required() was called -> schema_node::required == true.
//   b: leaf has no default_str -> treat as Required.
// ---------------------------------------------------------------------------

bool is_required_leaf(const schema_node& n, const leaf_node& leaf)
{
  if (n.required) {
    return true;
  }
  if (!leaf.default_str.has_value()) {
    return true;
  }
  return false;
}

// ---------------------------------------------------------------------------
// Default rendering. Suppress empty strings and missing defaults; show
// numbers, booleans, and non-empty strings verbatim.
// ---------------------------------------------------------------------------

std::optional<std::string> render_default_paren(const leaf_node& leaf)
{
  if (!leaf.default_str.has_value()) {
    return std::nullopt;
  }
  const std::string& s = *leaf.default_str;
  if (s.empty() || s == "\"\"") {
    return std::nullopt;
  }
  // Strip array-form brackets like "[127.0.0.1]" — the comment becomes noisy
  // otherwise. Leave any other punctuation as-is.
  if (s.size() >= 2 && s.front() == '[' && s.back() == ']') {
    std::string inner = s.substr(1, s.size() - 2);
    if (inner.empty()) {
      return std::nullopt;
    }
    return inner;
  }
  return s;
}

// ---------------------------------------------------------------------------
// Constraint clause: "Supported: [a - b]" / "Supported: [v1, v2, ...]".
// ---------------------------------------------------------------------------

std::string format_number(double v)
{
  // Drop trailing ".0" for integer-valued doubles for nicer reading.
  if (v == static_cast<long long>(v)) {
    return fmt::format("{}", static_cast<long long>(v));
  }
  return fmt::format("{}", v);
}

std::string render_constraints(const leaf_node& leaf)
{
  std::vector<std::string> parts;
  for (const auto& c : leaf.constraints) {
    std::visit(
        [&](auto&& v) {
          using T = std::decay_t<decltype(v)>;
          if constexpr (std::is_same_v<T, range_constraint>) {
            parts.push_back(fmt::format("Supported: [{} - {}]", format_number(v.min), format_number(v.max)));
          } else if constexpr (std::is_same_v<T, min_value_constraint>) {
            parts.push_back(fmt::format("Supported: [>= {}]", format_number(v.min)));
          } else if constexpr (std::is_same_v<T, max_value_constraint>) {
            parts.push_back(fmt::format("Supported: [<= {}]", format_number(v.max)));
          } else if constexpr (std::is_same_v<T, length_constraint>) {
            parts.push_back(fmt::format("Length: [{} - {}]", v.min, v.max));
          } else if constexpr (std::is_same_v<T, min_length_constraint>) {
            parts.push_back(fmt::format("Length: [>= {}]", v.min));
          } else if constexpr (std::is_same_v<T, max_length_constraint>) {
            parts.push_back(fmt::format("Length: [<= {}]", v.max));
          } else if constexpr (std::is_same_v<T, items_constraint>) {
            parts.push_back(fmt::format("Items: [{} - {}]", v.min, v.max));
          } else if constexpr (std::is_same_v<T, min_items_constraint>) {
            parts.push_back(fmt::format("Items: [>= {}]", v.min));
          } else if constexpr (std::is_same_v<T, max_items_constraint>) {
            parts.push_back(fmt::format("Items: [<= {}]", v.max));
          } else if constexpr (std::is_same_v<T, enum_constraint>) {
            parts.push_back(fmt::format("Supported: [{}]", fmt::join(v.values, ", ")));
          } else if constexpr (std::is_same_v<T, pattern_constraint>) {
            parts.push_back(fmt::format("Format: matches {}", v.regex));
          }
        },
        c);
  }
  // Booleans without an explicit enum_constraint still get an implicit "[false, true]" hint.
  if (parts.empty() && leaf.type == scalar_type::boolean) {
    parts.push_back("Supported: [false, true]");
  }
  // Free-text notes (e.g. "must be a valid IPv4 address") become "Format: <note>".
  for (const auto& n : leaf.notes) {
    parts.push_back(fmt::format("Format: {}", n));
  }
  return fmt::format("{}", fmt::join(parts, ". "));
}

// Collapses runs of whitespace (newlines, tabs, multiple spaces) into a
// single space. A trailing "# ..." comment must stay on one YAML line —
// embedded newlines from the original C++ description strings would break
// the file otherwise (the rest of the description would land outside the
// comment and YAML would try to parse it).
std::string single_line(const std::string& s)
{
  std::string out;
  out.reserve(s.size());
  bool last_space = false;
  for (char c : s) {
    const bool is_ws = (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f');
    if (is_ws) {
      if (!last_space && !out.empty()) {
        out += ' ';
      }
      last_space = true;
    } else {
      out += c;
      last_space = false;
    }
  }
  while (!out.empty() && out.back() == ' ') {
    out.pop_back();
  }
  return out;
}

// ---------------------------------------------------------------------------
// Compose the full trailing comment for a leaf.
//   "<Required|Optional> <TAG>[ (<default>)]. <description>[. <constraint>]."
// ---------------------------------------------------------------------------

std::string compose_leaf_comment(const schema_node& n, const leaf_node& leaf)
{
  std::string head = is_required_leaf(n, leaf) ? "Required " : "Optional ";
  head += type_tag(leaf);
  if (auto def = render_default_paren(leaf)) {
    head += " (";
    head += *def;
    head += ")";
  }
  head += '.';

  std::string out = head;
  if (!n.description.empty()) {
    out += ' ';
    out += n.description;
    if (out.back() != '.') {
      out += '.';
    }
  }
  std::string cstr = render_constraints(leaf);
  if (!cstr.empty()) {
    out += ' ';
    out += cstr;
    if (out.back() != '.') {
      out += '.';
    }
  }
  if (!leaf.fallback_source.empty()) {
    out += " Falls back to ";
    out += leaf.fallback_source;
    out += " if unset.";
  }
  return single_line(out);
}

// ---------------------------------------------------------------------------
// YAML payload rendering for a leaf — the bit before the comment.
// ---------------------------------------------------------------------------

std::string indent_spaces(int level, int width)
{
  return std::string(static_cast<std::size_t>(level * width), ' ');
}

std::string leaf_payload(const std::string& name, const leaf_node& leaf, int level, int width)
{
  // For arrays we emit "name:" alone — the items are listed below.
  if (leaf.is_scalar_array) {
    return fmt::format("{}{}:", indent_spaces(level, width), name);
  }
  const std::string& val = leaf.default_str.value_or("");
  return fmt::format("{}{}: {}", indent_spaces(level, width), name, val);
}

// ---------------------------------------------------------------------------
// Recursive walk: append lines for a node into \p out.
// ---------------------------------------------------------------------------

void walk_node(std::vector<line>& out, const schema_node& n, int level, std::size_t parent_align, const config_reference_options& opts);

void walk_group(std::vector<line>& out, const group_node& g, int level, const config_reference_options& opts)
{
  // Alignment scope for direct children of this group: starts at the next
  // index. All leaves added under this group share that scope.
  const std::size_t scope_start = out.size();
  for (const auto& child : g.children) {
    walk_node(out, child, level, scope_start, opts);
  }
  for (const auto& sb : g.shared_blocks) {
    for (const auto& child : sb.children) {
      walk_node(out, child, level, scope_start, opts);
    }
  }
}

void walk_array(std::vector<line>& out, const schema_node& n, const array_node& arr, int level, std::size_t parent_align, const config_reference_options& opts)
{
  // Header line: "name:" with a comment describing the array (typed TEXT).
  line header;
  header.payload = fmt::format("{}{}:", indent_spaces(level, opts.indent_width), n.name);
  std::string comment = "Optional TEXT.";
  if (!n.description.empty()) {
    comment += ' ';
    comment += n.description;
    if (comment.back() != '.') {
      comment += '.';
    }
  }
  comment += " Each list entry should begin with \"-\".";
  header.comment     = single_line(comment);
  header.align_group = parent_align;
  out.push_back(std::move(header));

  // Body: render one example entry from items_shape. First child of the
  // entry carries the "- " prefix; subsequent children align under it.
  //
  // Capture the starting index in the global list ONCE — every direct child
  // of the entry shares this as its alignment scope. (Building a local list
  // and copying would resample out.size() per row and break alignment.)
  if (arr.items_shape && !arr.items_shape->children.empty()) {
    const std::size_t entry_start = out.size();
    for (const auto& child : arr.items_shape->children) {
      walk_node(out, child, level + 1, entry_start, opts);
    }
    if (entry_start < out.size()) {
      // Replace leading spaces of the very first emitted line with "- ".
      std::string& first = out[entry_start].payload;
      const int    sub   = (level + 1) * opts.indent_width;
      if (static_cast<int>(first.size()) >= sub) {
        first.replace(sub - 2, 2, "- ");
      }
    }
  }
}

void walk_subgroup(std::vector<line>& out, const schema_node& n, const group_node& g, int level, std::size_t parent_align, const config_reference_options& opts)
{
  // Header line: "name:" with no trailing comment (subgroups don't get a
  // type/required tag — they're containers). We still allocate a scope row.
  line header;
  header.payload     = fmt::format("{}{}:", indent_spaces(level, opts.indent_width), n.name);
  header.comment     = ""; // groups have no trailing comment in srsRAN ref
  header.align_group = parent_align;
  out.push_back(std::move(header));

  // Children: their own alignment scope.
  walk_group(out, g, level + 1, opts);
}

void walk_leaf(std::vector<line>& out, const schema_node& n, const leaf_node& leaf, int level, std::size_t parent_align, const config_reference_options& opts)
{
  line ln;
  ln.payload     = leaf_payload(n.name, leaf, level, opts.indent_width);
  ln.comment     = compose_leaf_comment(n, leaf);
  ln.align_group = parent_align;
  out.push_back(std::move(ln));
}

void walk_node(std::vector<line>& out, const schema_node& n, int level, std::size_t parent_align, const config_reference_options& opts)
{
  std::visit(
      [&](auto&& body) {
        using B = std::decay_t<decltype(body)>;
        if constexpr (std::is_same_v<B, leaf_node>) {
          walk_leaf(out, n, body, level, parent_align, opts);
        } else if constexpr (std::is_same_v<B, group_node>) {
          walk_subgroup(out, n, body, level, parent_align, opts);
        } else if constexpr (std::is_same_v<B, array_node>) {
          walk_array(out, n, body, level, parent_align, opts);
        }
      },
      n.body);
}

// ---------------------------------------------------------------------------
// Render the line list, aligning "#" columns per alignment scope.
// ---------------------------------------------------------------------------

std::string render_lines(const std::vector<line>& lines, const config_reference_options& opts)
{
  // Pass 1: per scope, find the longest payload width.
  std::vector<std::size_t> scope_width(lines.size(), 0);
  for (std::size_t i = 0; i < lines.size(); ++i) {
    const auto& ln = lines[i];
    if (ln.comment.empty()) {
      continue; // payload-only lines don't contribute to alignment
    }
    if (scope_width[ln.align_group] < ln.payload.size()) {
      scope_width[ln.align_group] = ln.payload.size();
    }
  }

  // Pass 2: emit.
  std::string out;
  for (const auto& ln : lines) {
    if (ln.comment.empty()) {
      out += ln.payload;
      out += '\n';
      continue;
    }
    std::size_t target = scope_width[ln.align_group];
    if (target < ln.payload.size()) {
      target = ln.payload.size();
    }
    target += static_cast<std::size_t>(opts.comment_gap);
    out += ln.payload;
    out += std::string(target - ln.payload.size(), ' ');
    out += "# ";
    out += ln.comment;
    out += '\n';
  }
  return out;
}

} // namespace

std::string emit_config_reference(const schema_node& root, const config_reference_options& opts)
{
  std::string head;
  for (const auto& hl : opts.header_lines) {
    head += "# ";
    head += hl;
    head += '\n';
  }
  if (!opts.header_lines.empty()) {
    head += '\n';
  }

  std::vector<line> lines;
  std::visit(
      [&](auto&& body) {
        using B = std::decay_t<decltype(body)>;
        if constexpr (std::is_same_v<B, group_node>) {
          walk_group(lines, body, 0, opts);
        } else if constexpr (std::is_same_v<B, leaf_node>) {
          walk_leaf(lines, root, body, 0, 0, opts);
        } else if constexpr (std::is_same_v<B, array_node>) {
          walk_array(lines, root, body, 0, 0, opts);
        }
      },
      root.body);

  return head + render_lines(lines, opts);
}

} // namespace config
} // namespace ocudu
