// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "pcap_slot.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/signal_observer.h"
#include <deque>
#include <memory>
#include <string>
#include <unordered_map>

namespace ocudu {
namespace app_services {

struct pcap_service_dependencies {
  /// Signal dispatcher used to flush PCAPs on shutdown.
  signal_dispatcher& signal_source;
  /// Logger used by the PCAP manager (e.g. for deduplication and upgrade messages).
  ocudulog::basic_logger& logger;
};

/// \brief Centralized owner of the application's PCAP sinks.
///
/// The manager owns every PCAP created in the application and drives their lifecycle (flush-on-signal,
/// close, flush, reset), but knows nothing about the concrete PCAP types: components register \ref
/// pcap_slot_base slots (e.g. \ref dlt_pcap_slot) that carry their own writer factories, so the service
/// stays independent of the components using it and applications are only linked with the PCAP tools they
/// actually use.
class pcap_service
{
public:
  /// \brief Construct the PCAP manager from explicit dependencies.
  /// \param dependencies Service dependencies used to wire the PCAP manager.
  explicit pcap_service(const pcap_service_dependencies& dependencies);

  /// \brief Registers (or returns the already registered) shared PCAP slot.
  ///
  /// Shared slots are deduplicated by name: they model one PCAP file referenced by several components (e.g.
  /// a control-plane layer present in more than one application unit). Priority rules:
  /// - The first registration instantiates a real writer if \c enabled, and a null sink (no-op) otherwise.
  /// - The enabled state has priority over the registration order: if the PCAP was registered disabled and a
  ///   later registration requests it enabled, the null sink is transparently replaced by a real writer using
  ///   the requesting component's filename. References obtained earlier remain valid and start writing.
  /// - A PCAP registered enabled is never disabled nor re-pointed by later registrations (a conflicting
  ///   filename logs a warning and the first one wins).
  ///
  /// \param name Deduplication name of the PCAP.
  /// \param enabled Whether the PCAP is enabled.
  /// \param filename Filename of the PCAP file.
  /// \param variant Component-specific attribute used for mismatch diagnostics ("" if not applicable).
  /// \param slot Slot provided by the registering component; only stored on first registration, discarded
  /// otherwise.
  /// \param exec Executor used by the PCAP writer backend; null when the PCAP is disabled (executors of
  /// disabled PCAPs are not created by the worker manager, so their getters must not be called). An upgrade
  /// triggered by a later enabled registration uses that registration's executor.
  /// \return Reference to the slot registered under \p name; valid for the manager's lifetime.
  pcap_slot_base& register_shared_pcap_slot(const std::string&              name,
                                            bool                            enabled,
                                            const std::string&              filename,
                                            const std::string&              variant,
                                            std::unique_ptr<pcap_slot_base> slot,
                                            task_executor*                  exec = nullptr);

  /// \brief Registers a PCAP slot that is never deduplicated: every call creates a new instance.
  ///
  /// Use this for PCAPs of which each component owns its own file (e.g. per-component E2 PCAPs).
  ///
  /// \param enabled Whether the PCAP is enabled.
  /// \param filename Filename of the PCAP file.
  /// \param slot Slot provided by the registering component; always stored.
  /// \param exec Executor used by the PCAP writer backend; null when the PCAP is disabled (executors of
  /// disabled PCAPs are not created by the worker manager, so their getters must not be called).
  /// \return Reference to the registered slot; valid for the manager's lifetime.
  pcap_slot_base& register_unique_pcap_slot(bool                            enabled,
                                            const std::string&              filename,
                                            std::unique_ptr<pcap_slot_base> slot,
                                            task_executor*                  exec = nullptr);

  /// \brief Close (and flush) all the PCAPs without destroying the objects.
  void close();

  /// \brief Flush all the PCAPs.
  void flush();

  /// \brief Close and destroy all the PCAPs. Handed-out references stay valid but become no-ops; the manager
  /// can be reused afterwards.
  void reset();

  /// \brief RAII guard that performs an ordered PCAP shutdown (log + close) when destroyed.
  ///
  /// This removes the repeated \c on_pcap_close / \c on_pcap_close_init scope-exit boilerplate from every
  /// application \c main(). Move-only.
  ///
  /// \par Invariant
  /// On construction the session captures a reference to its owner \ref pcap_service but performs no action;
  /// the banner log message and the actual \c close() are emitted from the destructor, so the session is safe
  /// to move before the destroying scope exits. Destroying a moved-from session is a no-op.
  class session
  {
  public:
    session() = default;
    session(pcap_service& m, ocudulog::basic_logger& logger) : mgr(&m), log(&logger) {}
    ~session()
    {
      if (mgr == nullptr) {
        return;
      }
      if (log != nullptr) {
        log->info("Closing PCAP files...");
      }
      mgr->close();
      if (log != nullptr) {
        log->info("PCAP files successfully closed.");
      }
    }
    session(const session&)            = delete;
    session& operator=(const session&) = delete;
    session(session&& other) noexcept : mgr(other.mgr), log(other.log) { other.mgr = nullptr; }
    session& operator=(session&& other) noexcept
    {
      if (this != &other) {
        mgr       = other.mgr;
        log       = other.log;
        other.mgr = nullptr;
      }
      return *this;
    }

  private:
    pcap_service*           mgr = nullptr;
    ocudulog::basic_logger* log = nullptr;
  };

  /// \brief Open a PCAP session bound to this manager.
  /// \param log Logger used to report the shutdown banner.
  /// \return RAII guard whose destruction closes the PCAPs.
  ///
  /// The returned \ref session owns the shutdown side-effect: when it goes out of scope the manager's PCAPs are
  /// closed in order and a completion banner is logged. This is the recommended way to bind a manager's lifetime
  /// to a scope in an application \c main().
  session open_session(ocudulog::basic_logger& log) { return session{*this, log}; }

  ~pcap_service();

private:
  /// Storage for a registered PCAP slot and its signal observer.
  struct slot_entry {
    std::unique_ptr<pcap_slot_base>  slot; ///< Type-erased sink owned with the registering component's types.
    std::unique_ptr<signal_observer> sig_handler;
    bool                             enabled = false;
    bool                             active  = false; ///< False after reset(), until the slot is re-registered.
    std::string                      filename;
    std::string                      variant; ///< Component-specific attribute (e.g. a PCAP sub-type).
  };

  /// Activates a freshly installed slot: instantiate the sink and attach the flush-on-signal observer.
  pcap_slot_base& activate_slot(slot_entry& entry, bool enabled, const std::string& filename, task_executor* exec);

  /// Shared PCAP slots keyed by deduplication name. Node-based storage: the entries keep their addresses
  /// while the map changes.
  std::unordered_map<std::string, slot_entry> shared_pcap_slots;

  /// Never-deduplicated PCAP slots. A deque keeps the addresses of the entries stable while it grows.
  std::deque<slot_entry> unique_pcap_slots;

  signal_dispatcher&      signal_source;
  ocudulog::basic_logger& logger;
};

} // namespace app_services
} // namespace ocudu
