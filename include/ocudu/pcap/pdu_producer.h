// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include <memory>
#include <type_traits>

namespace ocudu {

/// \brief Non-owning, allocation-free view of a nullary callable returning \c R.
///
/// Lightweight counterpart of \c std::function<R()> for the lazy PCAP write paths: it only stores a pointer to
/// the wrapped callable and an invoker function, so wrapping a lambda of any size never heap-allocates.
/// (A \c std::function would allocate for lambdas larger than its small-buffer optimization, which is the case
/// for the per-slot write pass of the MAC and for the ASN.1 packing closures of the gateways.)
///
/// The wrapped callable is not owned and must remain alive for the duration of the call. This is safe because
/// the PCAP sinks always invoke the view synchronously (inline in \c push_pdu() / \c push_pdus()).
///
/// The view is deliberately copyable, like \c span or \c std::string_view: a copy is just another view of the
/// same callable, so it neither extends nor affects ownership, and deleting the copy constructor would not
/// remove the (inherent to any non-owning view) dangling hazard pinned by the synchronous-invocation contract.
///
/// \note Only object callables are supported: pass a lambda around a named free function, as erasing a function
/// reference through an object pointer is conditionally supported.
///
/// \tparam R Return type of the wrapped callable (e.g. \c void for the batch write pass or
///           \c std::optional<byte_buffer> for a lazy PDU producer).
template <typename R>
class pdu_producer_view
{
public:
  /// Wraps a no-argument callable. Deliberately not explicit: lambdas convert implicitly.
  /// Only nullary callables returning something convertible to \c R are accepted, so that the view never
  /// competes with other \c push_pdu() overloads in overload resolution.
  template <typename Fn,
            typename = std::enable_if_t<!std::is_same_v<std::decay_t<Fn>, pdu_producer_view> &&
                                        std::is_convertible_v<std::invoke_result_t<Fn&>, R>>>
  pdu_producer_view(Fn&& fn) :
    callable(const_cast<void*>(static_cast<const void*>(std::addressof(fn)))),
    // The invoker recovers the callable type with remove_reference so that a const-qualified Fn keeps its
    // constness: decay_t would strip it and select a non-const operator() overload.
    invoker([](void* p) -> R { return (*static_cast<std::remove_reference_t<Fn>*>(p))(); })
  {
  }

  /// Invokes the wrapped callable.
  R operator()() const { return invoker(callable); }

private:
  /// Points at the wrapped callable; not owned and only valid for the duration of the call. The pointee is
  /// never modified through this pointer: the const_cast is only needed because a const lambda binds to \c Fn.
  void* callable;
  /// Invokes the callable pointed to by \ref callable.
  R (*invoker)(void* callable);
};

static_assert(sizeof(pdu_producer_view<void>) == 2 * sizeof(void*), "pdu_producer_view must stay allocation-free");

} // namespace ocudu
