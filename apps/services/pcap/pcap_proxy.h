// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Late-binding proxy implementation of the \c dlt_pcap interface.
///
/// This proxy is the architectural bridge between the application \c main() and the \ref pcap_service.
/// It lets a business-domain layer hold a reference to a PCAP sink (\c dlt_pcap&) before the real writer
/// has been instantiated, by behaving as a no-op until the \ref pcap_service connects it to the concrete sink.
///
/// \par Threading
/// Once connected, the proxy forwards calls to the underlying PCAP writer from the calling thread;
/// thread-safety of those forwarded calls is governed by the writer itself, not by the proxy. The proxied target
/// is stored atomically, so a push racing a \c connect()/\c disconnect() never observes a torn pointer.

#pragma once

#include "ocudu/pcap/dlt_pcap.h"
#include <atomic>
#include <utility>

namespace ocudu {
namespace app_services {

/// \brief Proxy implementation of the dlt_pcap interface with late binding.
///
/// Until \c connect() is called, the proxy behaves as a null sink (no-op). Once a target PCAP is connected,
/// all calls are forwarded to it. This allows application units to receive a \c dlt_pcap reference before the
/// actual PCAP writer has been created by the \ref pcap_service, removing ordering dependencies in main().
///
/// Pattern based on \c metrics_notifier_proxy_impl.
///
/// \par Threading
/// The target pointer is atomic (relaxed ordering), so a \c push_pdu() racing with \c connect() or
/// \c disconnect() can never observe a torn pointer: it either sees no target (no-op) or a fully connected
/// writer. \c connect() and \c disconnect() are still only meant to be called by the \ref pcap_service from the
/// application setup thread, as the lifetime of a replaced target is not protected against concurrent
/// dereferences (see the upgrade rules of \c pcap_service::register_shared_pcap_slot).
class dlt_pcap_proxy : public dlt_pcap
{
public:
  // See interface for documentation.
  void flush() override
  {
    dlt_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->flush();
    }
  }

  // See interface for documentation.
  void close() override
  {
    dlt_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->close();
    }
  }

  // See interface for documentation.
  void push_pdu(const_span<uint8_t> pdu) override
  {
    dlt_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(pdu);
    }
  }

  // See interface for documentation.
  void push_pdu(byte_buffer pdu) override
  {
    dlt_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(std::move(pdu));
    }
  }

  // See interface for documentation.
  void push_pdu(const pdu_producer& make_pdu) override
  {
    dlt_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(make_pdu);
    }
  }

  /// \brief Connect the proxy to a real PCAP writer.
  void connect(dlt_pcap& pcap) { target.store(&pcap, std::memory_order_relaxed); }

  /// \brief Detach the proxy. After this call the proxy becomes a no-op until \c connect() is called again.
  void disconnect() { target.store(nullptr, std::memory_order_relaxed); }

private:
  /// Target PCAP writer; null while the proxy is detached. Atomically swapped by \c connect()/\c disconnect()
  /// so that a racing push never dereferences a torn pointer (see the class threading notes).
  std::atomic<dlt_pcap*> target{nullptr};
};

} // namespace app_services
} // namespace ocudu
