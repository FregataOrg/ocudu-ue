// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief PCAP slots that plug application-layer PCAPs into the \ref pcap_service lifecycle.
///
/// A slot is the type-erased handle the \ref pcap_service drives: it instantiates, upgrades, deactivates,
/// closes and flushes the concrete PCAP sink, while the sink type itself (and its writer factory) stays with
/// the component that registers the slot. The manager thereby knows nothing about which PCAP types exist or
/// which component owns them.

#pragma once

#include "pcap_proxy.h"
#include "ocudu/pcap/dlt_pcap.h"
#include <memory>
#include <string>

namespace ocudu {
namespace app_services {

/// \brief Type-erased PCAP slot driven by the pcap_service.
///
/// A component that owns a PCAP sink registers a slot in the manager, which then handles the sink's
/// lifecycle: deduplication by name, disabled->enabled upgrade, flush-on-signal observer and
/// close/flush/reset. The service stays independent of the concrete PCAP interfaces, so applications are
/// only linked with the PCAP tools they actually use.
class pcap_slot_base
{
public:
  virtual ~pcap_slot_base() = default;

  /// \brief Instantiate the sink for the first time (real writer when \c enabled, null sink otherwise) and
  /// connect it to the stable proxy handed out by the registering component.
  ///
  /// \param enabled Whether the PCAP is enabled.
  /// \param filename Filename of the PCAP file.
  /// \param exec Executor used by the PCAP writer backend; null when the PCAP is disabled (executors of
  /// disabled PCAPs are not created by the worker manager, so their getters must not be called).
  virtual void instantiate(bool enabled, const std::string& filename, task_executor* exec) = 0;

  /// \brief Replace the current (null) sink with a real writer, reconnecting the stable proxy.
  ///
  /// \param filename Filename of the PCAP file requested by the registering component.
  /// \param exec Executor provided by the upgrading component; must not be null, as an upgrade always
  /// instantiates a real writer.
  virtual void upgrade(const std::string& filename, task_executor* exec) = 0;

  /// \brief Destroy the sink and detach the handed-out proxies; they become no-ops until the slot is
  /// instantiated again. Used by pcap_service::reset().
  virtual void deactivate() = 0;

  /// Close the underlying sink.
  virtual void close_sink() = 0;

  /// Flush the underlying sink.
  virtual void flush_sink() = 0;
};

/// \brief Generic slot for any \c dlt_pcap-based PCAP, with the writer factory injected by the caller.
///
/// The factory (e.g. \c create_ngap_pcap, \c create_gtpu_pcap) selects the concrete DLT encoder; this class
/// only wires the created writer into a stable \ref dlt_pcap_proxy and implements the slot lifecycle.
class dlt_pcap_slot final : public pcap_slot_base
{
public:
  /// Type of the factory functions that instantiate a DLT PCAP writer (e.g. \c create_ngap_pcap).
  using factory_fn = std::unique_ptr<dlt_pcap> (*)(const std::string& filename, task_executor& exec);

  /// \param factory Factory that instantiates the concrete DLT PCAP writer.
  explicit dlt_pcap_slot(factory_fn factory_) : factory(factory_) {}

  // See interface for documentation.
  void instantiate(bool enabled, const std::string& filename, task_executor* exec) override
  {
    writer = enabled ? factory(filename, *exec) : create_null_dlt_pcap();
    prox.connect(*writer);
  }

  // See interface for documentation.
  void upgrade(const std::string& filename, task_executor* exec) override
  {
    prox.disconnect();
    writer = factory(filename, *exec);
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

  /// \brief Stable sink handed out to consumers; survives every writer replacement performed by the manager.
  dlt_pcap_proxy& proxy() { return prox; }

private:
  factory_fn                factory;
  std::unique_ptr<dlt_pcap> writer;
  dlt_pcap_proxy            prox;
};

} // namespace app_services
} // namespace ocudu
