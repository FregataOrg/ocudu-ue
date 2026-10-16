// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief DU-specific late-binding PCAP proxies and slots for the MAC and RLC PCAPs.
///
/// The MAC and RLC PCAP writers are only used by the DU, so their late-binding proxies and lifecycle slots live
/// in the DU unit layer instead of the PCAP application service: the service stays generic (it only knows the
/// type-erased \ref ocudu::app_services::pcap_slot_base interface) and an application without a DU is not linked
/// with the MAC/RLC PCAP tools. The \ref mac_pcap_slot and \ref rlc_pcap_slot plug into the
/// \ref ocudu::app_services::pcap_service, which drives the deduplication, the disabled->enabled upgrade, the
/// flush-on-signal observer and the close/flush/reset lifecycle on their behalf.

#pragma once

#include "apps/services/pcap/pcap_slot.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/pcap/rlc_pcap.h"
#include <atomic>
#include <memory>
#include <utility>

namespace ocudu {

/// \brief Proxy implementation of the mac_pcap interface with late binding.
///
/// Until \c connect() is called, the proxy behaves as a null sink (no-op). Once a target PCAP is connected,
/// all calls are forwarded to it. This allows the DU to receive a \c mac_pcap reference before the actual PCAP
/// writer has been created by the \ref app_services::pcap_service, removing ordering dependencies in main().
///
/// \par Threading
/// The target pointer is atomic (relaxed ordering), so a \c push_pdu() racing with \c connect() or
/// \c disconnect() can never observe a torn pointer: it either sees no target (no-op) or a fully connected
/// writer. \c connect() and \c disconnect() are still only meant to be called by the PCAP slot from the
/// application setup thread, as the lifetime of a replaced target is not protected against concurrent
/// dereferences (see the upgrade rules of \ref app_services::pcap_service::register_shared_pcap_slot).
class mac_pcap_proxy : public mac_pcap
{
public:
  // See interface for documentation.
  void flush() override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->flush();
    }
  }

  // See interface for documentation.
  void close() override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->close();
    }
  }

  // See interface for documentation.
  void push_pdu(const mac_nr_context_info& context, const_span<uint8_t> pdu) override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, pdu);
    }
  }

  // See interface for documentation.
  void push_pdu(const mac_nr_context_info& context, byte_buffer pdu) override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, std::move(pdu));
    }
  }

  // See interface for documentation.
  void push_pdu(const mac_nr_context_info& context, const pdu_producer& make_pdu) override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, make_pdu);
    }
  }

  // See interface for documentation.
  void push_pdus(const pdu_batch_writer& write_fn) override
  {
    mac_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdus(write_fn);
    }
  }

  /// \brief Connect the proxy to a real PCAP writer.
  void connect(mac_pcap& pcap) { target.store(&pcap, std::memory_order_relaxed); }

  /// \brief Detach the proxy. After this call the proxy becomes a no-op until \c connect() is called again.
  void disconnect() { target.store(nullptr, std::memory_order_relaxed); }

private:
  /// Target PCAP writer; null while the proxy is detached. Atomically swapped by \c connect()/\c disconnect()
  /// so that a racing push never dereferences a torn pointer.
  std::atomic<mac_pcap*> target{nullptr};
};

/// \brief Proxy implementation of the rlc_pcap interface with late binding.
///
/// See \ref mac_pcap_proxy for details on the late-binding pattern.
class rlc_pcap_proxy : public rlc_pcap
{
public:
  // See interface for documentation.
  void flush() override
  {
    rlc_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->flush();
    }
  }

  // See interface for documentation.
  void close() override
  {
    rlc_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->close();
    }
  }

  // See interface for documentation.
  void push_pdu(const pcap_rlc_pdu_context& context, const span<uint8_t> pdu) override
  {
    rlc_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, pdu);
    }
  }

  // See interface for documentation.
  void push_pdu(const pcap_rlc_pdu_context& context, const byte_buffer_slice& pdu) override
  {
    rlc_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, pdu);
    }
  }

  // See interface for documentation.
  void push_pdu(const pcap_rlc_pdu_context& context, const pdu_producer& make_pdu) override
  {
    rlc_pcap* tgt = target.load(std::memory_order_relaxed);
    if (tgt != nullptr) {
      tgt->push_pdu(context, make_pdu);
    }
  }

  /// \brief Connect the proxy to a real PCAP writer.
  void connect(rlc_pcap& pcap) { target.store(&pcap, std::memory_order_relaxed); }

  /// \brief Detach the proxy. After this call the proxy becomes a no-op until \c connect() is called again.
  void disconnect() { target.store(nullptr, std::memory_order_relaxed); }

private:
  /// Target PCAP writer; null while the proxy is detached. Atomically swapped by \c connect()/\c disconnect()
  /// so that a racing push never dereferences a torn pointer.
  std::atomic<rlc_pcap*> target{nullptr};
};

/// \brief MAC PCAP slot that plugs the DU MAC PCAP into the \ref app_services::pcap_service lifecycle.
///
/// Implements the type-erased \ref app_services::pcap_slot_base interface: the manager instantiates, upgrades,
/// deactivates, closes and flushes the sink through it, while the DU-side writer creation stays in the DU unit
/// layer. The stable \ref mac_pcap_proxy handed out to consumers survives every writer replacement.
class mac_pcap_slot final : public app_services::pcap_slot_base
{
public:
  /// \param type MAC PCAP type ("udp" or "dlt").
  explicit mac_pcap_slot(mac_pcap_type type_) : type(type_) {}

  // See interface for documentation.
  void instantiate(bool enabled, const std::string& filename, task_executor* exec) override
  {
    writer = enabled ? create_mac_pcap(filename, type, *exec) : create_null_mac_pcap();
    prox.connect(*writer);
  }

  // See interface for documentation.
  void upgrade(const std::string& filename, task_executor* exec) override
  {
    prox.disconnect();
    writer = create_mac_pcap(filename, type, *exec);
    prox.connect(*writer);
  }

  // See interface for documentation.
  void deactivate() override
  {
    writer.reset();
    prox.disconnect();
  }

  // See interface for documentation.
  void close_sink() override
  {
    if (writer != nullptr) {
      writer->close();
    }
  }

  // See interface for documentation.
  void flush_sink() override
  {
    if (writer != nullptr) {
      writer->flush();
    }
  }

  /// \brief Stable sink handed out to the DU; survives every writer replacement performed by the manager.
  mac_pcap_proxy& proxy() { return prox; }

private:
  mac_pcap_type             type;
  std::unique_ptr<mac_pcap> writer;
  mac_pcap_proxy            prox;
};

/// \brief RLC PCAP slot that plugs the DU RLC PCAP into the \ref app_services::pcap_service lifecycle.
///
/// See \ref mac_pcap_slot for details; \c capture_srb / \c capture_drb map the configured radio bearer type
/// ("all", "srb" or "drb") onto the writer creation flags.
class rlc_pcap_slot final : public app_services::pcap_slot_base
{
public:
  /// \param capture_srb Whether SRBs are captured.
  /// \param capture_drb Whether DRBs are captured.
  rlc_pcap_slot(bool capture_srb_, bool capture_drb_) : capture_srb(capture_srb_), capture_drb(capture_drb_) {}

  // See interface for documentation.
  void instantiate(bool enabled, const std::string& filename, task_executor* exec) override
  {
    writer = enabled ? create_rlc_pcap(filename, *exec, capture_srb, capture_drb) : create_null_rlc_pcap();
    prox.connect(*writer);
  }

  // See interface for documentation.
  void upgrade(const std::string& filename, task_executor* exec) override
  {
    prox.disconnect();
    writer = create_rlc_pcap(filename, *exec, capture_srb, capture_drb);
    prox.connect(*writer);
  }

  // See interface for documentation.
  void deactivate() override
  {
    writer.reset();
    prox.disconnect();
  }

  // See interface for documentation.
  void close_sink() override
  {
    if (writer != nullptr) {
      writer->close();
    }
  }

  // See interface for documentation.
  void flush_sink() override
  {
    if (writer != nullptr) {
      writer->flush();
    }
  }

  /// \brief Stable sink handed out to the DU; survives every writer replacement performed by the manager.
  rlc_pcap_proxy& proxy() { return prox; }

private:
  bool                      capture_srb;
  bool                      capture_drb;
  std::unique_ptr<rlc_pcap> writer;
  rlc_pcap_proxy            prox;
};

} // namespace ocudu
