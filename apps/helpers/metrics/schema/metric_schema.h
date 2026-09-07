// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/adt/to_array.h"
#include "ocudu/ran/slot_point.h"
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>
#include <variant>

namespace ocudu {
namespace app_helpers {
namespace metrics_schema {

/// Unit a metric value is expressed in.
enum class metric_unit { none, bps, usec, nsec, msec, seconds, db, dbm, percent, slots, prbs, bytes };

/// Rendering of a metric value in the log.
enum class display_format { integer, fixed, eng_si, hex, slot, enumeration, boolean };

/// Value emitted in JSON when a metric has no value for a report period. The log always renders "n/a".
enum class absent_policy { never, omit, zero, sentinel };

/// Representation a metric value is carried in.
enum class value_kind { unsigned_integer, signed_integer, floating_point, boolean, string, slot };

/// Number of instances a node has within its parent.
enum class cardinality { single, array };

/// \brief How a node reaches the log.
///
/// A flattened node writes its metrics straight into the log line of its parent, without a key of its
/// own. It still nests under its key in JSON.
enum class log_emit { line, inlined, flattened, omitted };

/// Reason a node may be missing from the output.
enum class presence_kind { always, config, runtime, variant };

/// Metric value passed between an extractor and a renderer. Monostate means absent.
using metric_value = std::variant<std::monostate, uint64_t, int64_t, double, bool, std::string_view, slot_point>;

/// Reads a scalar metric from the object owning it.
using scalar_extractor = void (*)(const void* obj, metric_value& out);

/// Invoked once per element of an array metric.
using element_visitor = void (*)(void* ctx, const metric_value& elem);

/// Reads an array metric, invoking \c visit for each element.
using array_extractor = void (*)(const void* obj, void* ctx, element_visitor visit);

/// Invoked once per child object of a node member.
using child_visitor = void (*)(void* ctx, const void* child);

/// Iterates the child object(s) held by \c parent, invoking \c visit for each.
using child_iterator = void (*)(const void* parent, void* ctx, child_visitor visit);

namespace detail {

/// Strips the optional a metric may be held in.
template <typename T>
struct unwrap_optional {
  using type = T;
};

template <typename T>
struct unwrap_optional<std::optional<T>> {
  using type = T;
};

template <typename T>
using unwrap_optional_t = typename unwrap_optional<T>::type;

/// Writes \c v into a metric value, narrowing it to one of the variant alternatives.
template <typename T>
void store(metric_value& out, const T& v)
{
  if constexpr (!std::is_same_v<T, unwrap_optional_t<T>>) {
    if (!v.has_value()) {
      out = std::monostate{};
      return;
    }
    store(out, *v);
  } else if constexpr (std::is_same_v<T, bool>) {
    out = v;
  } else if constexpr (std::is_enum_v<T>) {
    out = static_cast<uint64_t>(v);
  } else if constexpr (std::is_unsigned_v<T>) {
    out = static_cast<uint64_t>(v);
  } else if constexpr (std::is_integral_v<T>) {
    out = static_cast<int64_t>(v);
  } else if constexpr (std::is_floating_point_v<T>) {
    out = static_cast<double>(v);
  } else if constexpr (std::is_same_v<T, slot_point>) {
    out = v;
  } else if constexpr (std::is_same_v<T, std::string_view>) {
    out = v;
  } else {
    static_assert(sizeof(T) == 0, "type has no metric value representation");
  }
}

/// Representation carrying the type a metric is read from.
template <typename T>
constexpr value_kind kind_of()
{
  if constexpr (std::is_same_v<T, bool>) {
    return value_kind::boolean;
  } else if constexpr (std::is_same_v<T, slot_point>) {
    return value_kind::slot;
  } else if constexpr (std::is_same_v<T, std::string_view>) {
    return value_kind::string;
  } else if constexpr (std::is_floating_point_v<T>) {
    return value_kind::floating_point;
  } else if constexpr (std::is_enum_v<T> || std::is_unsigned_v<T>) {
    return value_kind::unsigned_integer;
  } else {
    return value_kind::signed_integer;
  }
}

/// Default rendering for the type a metric is read from.
template <typename T>
constexpr display_format default_display()
{
  if constexpr (std::is_same_v<T, bool>) {
    return display_format::boolean;
  } else if constexpr (std::is_same_v<T, slot_point>) {
    return display_format::slot;
  } else if constexpr (std::is_same_v<T, std::string_view>) {
    return display_format::enumeration;
  } else if constexpr (std::is_floating_point_v<T>) {
    return display_format::fixed;
  } else {
    return display_format::integer;
  }
}

template <typename T>
struct member_traits;

template <typename Class, typename Member>
struct member_traits<Member Class::*> {
  using class_type  = Class;
  using member_type = Member;
};

template <typename T>
struct function_traits;

template <typename Result, typename Class>
struct function_traits<Result (*)(const Class&)> {
  using class_type  = Class;
  using result_type = Result;
};

} // namespace detail

/// Decimals a fixed point metric is rendered with unless it asks for another number.
constexpr unsigned default_precision = 2;

/// Description of a single metric.
class field_descriptor
{
public:
  /// Constructs a metric. Use \ref metric, \ref array_metric or \ref derived_metric instead.
  constexpr field_descriptor(std::string_view name_,
                             std::string_view description_,
                             std::string_view source_,
                             metric_unit      unit_,
                             value_kind       kind_,
                             display_format   display_,
                             scalar_extractor extract_,
                             array_extractor  extract_array_) :
    name(name_),
    description(description_),
    source(source_),
    unit(unit_),
    kind(kind_),
    display(display_),
    extract(extract_),
    extract_array(extract_array_)
  {
  }

  constexpr std::string_view get_name() const { return name; }
  constexpr std::string_view get_description() const { return description; }
  constexpr std::string_view get_source() const { return source; }
  constexpr metric_unit      get_unit() const { return unit; }
  constexpr value_kind       get_kind() const { return kind; }
  constexpr display_format   get_display() const { return display; }
  /// Number of decimals a fixed point metric is rendered with. Meaningless for any other rendering.
  constexpr unsigned      get_precision() const { return precision; }
  constexpr absent_policy get_absent_policy() const { return absent; }
  constexpr int64_t       get_sentinel() const { return sentinel; }
  constexpr bool          belongs_to_log_prefix() const { return is_key; }
  constexpr bool          holds_array() const { return extract_array != nullptr; }

  /// Marks this metric as part of its node's log line prefix.
  constexpr field_descriptor as_key() const
  {
    field_descriptor copy = *this;
    copy.is_key           = true;
    return copy;
  }
  constexpr field_descriptor with_display(display_format d, unsigned precision_ = default_precision) const
  {
    field_descriptor copy = *this;
    copy.display          = d;
    copy.precision        = static_cast<uint8_t>(precision_);
    return copy;
  }
  constexpr field_descriptor with_source(std::string_view s) const
  {
    field_descriptor copy = *this;
    copy.source           = s;
    return copy;
  }
  constexpr field_descriptor when_absent(absent_policy p, int64_t sentinel_ = 0) const
  {
    field_descriptor copy = *this;
    copy.absent           = p;
    copy.sentinel         = sentinel_;
    return copy;
  }

  /// Reads the metric, leaving \c out empty when it has no value.
  void read(const void* obj, metric_value& out) const { extract(obj, out); }

  /// Reads an array metric, invoking \c visit for each element.
  void read_array(const void* obj, void* ctx, element_visitor visit) const { extract_array(obj, ctx, visit); }

private:
  std::string_view name;
  std::string_view description;
  std::string_view source;
  metric_unit      unit;
  value_kind       kind;
  display_format   display;
  uint8_t          precision = default_precision;
  absent_policy    absent    = absent_policy::never;
  int64_t          sentinel  = 0;
  bool             is_key    = false;
  scalar_extractor extract;
  array_extractor  extract_array;
};

/// Creates a metric read directly from a struct member.
template <auto MemberPtr>
constexpr field_descriptor
metric(std::string_view name, std::string_view description, metric_unit unit = metric_unit::none)
{
  using traits      = detail::member_traits<decltype(MemberPtr)>;
  using class_type  = typename traits::class_type;
  using member_type = detail::unwrap_optional_t<typename traits::member_type>;

  return field_descriptor(
      name,
      description,
      name,
      unit,
      detail::kind_of<member_type>(),
      detail::default_display<member_type>(),
      [](const void* obj, metric_value& out) { detail::store(out, static_cast<const class_type*>(obj)->*MemberPtr); },
      nullptr);
}

/// Creates a metric read from a sequence held by a struct member.
template <auto MemberPtr>
constexpr field_descriptor
array_metric(std::string_view name, std::string_view description, metric_unit unit = metric_unit::none)
{
  using traits       = detail::member_traits<decltype(MemberPtr)>;
  using class_type   = typename traits::class_type;
  using member_type  = typename traits::member_type;
  using element_type = std::decay_t<decltype(*std::begin(std::declval<const member_type&>()))>;

  return field_descriptor(name,
                          description,
                          name,
                          unit,
                          detail::kind_of<element_type>(),
                          detail::default_display<element_type>(),
                          nullptr,
                          [](const void* obj, void* ctx, element_visitor visit) {
                            metric_value value;
                            for (const auto& elem : static_cast<const class_type*>(obj)->*MemberPtr) {
                              detail::store(value, elem);
                              visit(ctx, value);
                            }
                          });
}

/// Creates a metric computed by \c Fn from the object holding it.
template <auto Fn>
constexpr field_descriptor
derived_metric(std::string_view name, std::string_view description, metric_unit unit = metric_unit::none)
{
  using traits      = detail::function_traits<decltype(Fn)>;
  using class_type  = typename traits::class_type;
  using result_type = std::decay_t<typename traits::result_type>;

  return field_descriptor(
      name,
      description,
      "derived",
      unit,
      detail::kind_of<result_type>(),
      detail::default_display<result_type>(),
      [](const void* obj, metric_value& out) { detail::store(out, Fn(*static_cast<const class_type*>(obj))); },
      nullptr);
}

class schema_node;

/// \brief A node nested inside another node.
///
/// Carries everything that depends on where the child sits rather than on what it describes: its key,
/// how many instances it has and why it may be missing from the output.
class schema_child
{
public:
  constexpr schema_child(std::string_view   name_,
                         cardinality        card_,
                         child_iterator     for_each_,
                         const schema_node* node_) :
    name(name_), card(card_), for_each(for_each_), node(node_)
  {
  }

  constexpr std::string_view   get_name() const { return name; }
  constexpr cardinality        get_cardinality() const { return card; }
  constexpr presence_kind      get_presence() const { return presence; }
  constexpr std::string_view   get_presence_arg() const { return presence_arg; }
  constexpr const schema_node* get_node() const { return node; }

  /// Iterates the child object(s) held by \c parent, invoking \c visit for each.
  void for_each_child(const void* parent, void* ctx, child_visitor visit) const { for_each(parent, ctx, visit); }

  /// Returns whether \c parent reports this child at all.
  bool is_reported_by(const void* parent) const { return is_present == nullptr || is_present(parent); }

  /// Reports this child only while \c Fn holds for the parent.
  template <auto Fn>
  constexpr schema_child present_when() const
  {
    using class_type = typename detail::function_traits<decltype(Fn)>::class_type;

    schema_child copy = *this;
    copy.is_present   = [](const void* parent) { return Fn(*static_cast<const class_type*>(parent)); };
    return copy;
  }

  constexpr schema_child gated_by_config(std::string_view option) const
  {
    schema_child copy = *this;
    copy.presence     = presence_kind::config;
    copy.presence_arg = option;
    return copy;
  }
  constexpr schema_child gated_by_runtime() const
  {
    schema_child copy = *this;
    copy.presence     = presence_kind::runtime;
    return copy;
  }
  constexpr schema_child gated_by_variant(std::string_view alternative) const
  {
    schema_child copy = *this;
    copy.presence     = presence_kind::variant;
    copy.presence_arg = alternative;
    return copy;
  }

private:
  std::string_view name;
  cardinality      card;
  presence_kind    presence     = presence_kind::always;
  std::string_view presence_arg = {};
  child_iterator   for_each;
  bool (*is_present)(const void* parent) = nullptr;
  const schema_node* node;
};

/// \brief Description of one struct in the metrics tree.
///
/// Nodes hold only their local name, carried by the parent's \ref schema_child; the dotted path of a
/// node is composed while walking the tree. This lets one node be reached from several parents.
class schema_node
{
public:
  /// Constructs a node describing \c struct_name_. Use \ref make_node instead.
  constexpr explicit schema_node(std::string_view struct_name_) : struct_name(struct_name_) {}

  constexpr std::string_view get_struct_name() const { return struct_name; }
  constexpr bool             is_generated() const { return generated; }
  constexpr log_emit         get_log_emit() const { return emit; }
  constexpr std::string_view get_log_prefix() const { return log_prefix; }

  constexpr span<const field_descriptor> get_fields() const { return fields; }
  constexpr span<const schema_child>     get_children() const { return children; }

  /// Renders this node as its own log line, prefixed by \c prefix and its key metrics.
  constexpr schema_node logged_as_line(std::string_view prefix) const
  {
    schema_node copy = *this;
    copy.emit        = log_emit::line;
    copy.log_prefix  = prefix;
    return copy;
  }
  /// Renders this node inside the log line of its parent, keyed by its name.
  constexpr schema_node logged_inline() const
  {
    schema_node copy = *this;
    copy.emit        = log_emit::inlined;
    return copy;
  }
  /// Renders the metrics of this node directly into the log line of its parent.
  constexpr schema_node logged_flattened() const
  {
    schema_node copy = *this;
    copy.emit        = log_emit::flattened;
    return copy;
  }
  constexpr schema_node not_logged() const
  {
    schema_node copy = *this;
    copy.emit        = log_emit::omitted;
    return copy;
  }
  /// Marks the output of this node as still hand written rather than schema generated.
  constexpr schema_node not_generated() const
  {
    schema_node copy = *this;
    copy.generated   = false;
    return copy;
  }

  constexpr schema_node with_fields(span<const field_descriptor> f) const
  {
    schema_node copy = *this;
    copy.fields      = f;
    return copy;
  }
  constexpr schema_node with_children(span<const schema_child> c) const
  {
    schema_node copy = *this;
    copy.children    = c;
    return copy;
  }

private:
  std::string_view             struct_name;
  bool                         generated  = true;
  log_emit                     emit       = log_emit::line;
  std::string_view             log_prefix = {};
  span<const field_descriptor> fields     = {};
  span<const schema_child>     children   = {};
};

/// Creates a node describing \c struct_name.
constexpr schema_node make_node(std::string_view struct_name)
{
  return schema_node(struct_name);
}

/// Creates a child edge to a node holding exactly one object.
template <auto MemberPtr>
constexpr schema_child single_child(std::string_view name, const schema_node& node)
{
  using class_type = typename detail::member_traits<decltype(MemberPtr)>::class_type;

  return schema_child(
      name,
      cardinality::single,
      [](const void* parent, void* ctx, child_visitor visit) {
        visit(ctx, &(static_cast<const class_type*>(parent)->*MemberPtr));
      },
      &node);
}

/// \brief Creates a child edge to a node describing the parent object itself.
///
/// Lets one struct be reported as several nested objects, each with its own metrics.
constexpr schema_child self_child(std::string_view name, const schema_node& node)
{
  return schema_child(
      name, cardinality::single, [](const void* parent, void* ctx, child_visitor visit) { visit(ctx, parent); }, &node);
}

/// Creates a child edge to a node holding a sequence of objects.
template <auto MemberPtr>
constexpr schema_child array_child(std::string_view name, const schema_node& node)
{
  using class_type = typename detail::member_traits<decltype(MemberPtr)>::class_type;

  return schema_child(
      name,
      cardinality::array,
      [](const void* parent, void* ctx, child_visitor visit) {
        for (const auto& elem : static_cast<const class_type*>(parent)->*MemberPtr) {
          visit(ctx, &elem);
        }
      },
      &node);
}

/// Converts a unit into the suffix appended to engineering notation values in the log.
std::string_view to_suffix(metric_unit unit);

/// Converts a unit into its schema name.
std::string_view to_string(metric_unit unit);

/// Converts a rendering into its schema name.
std::string_view to_string(display_format fmt);

/// Converts an absent value policy into its schema name.
std::string_view to_string(absent_policy policy);

/// Converts a value representation into its schema name.
std::string_view to_string(value_kind kind);

} // namespace metrics_schema
} // namespace app_helpers
} // namespace ocudu
