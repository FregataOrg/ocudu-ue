// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "pcap_service.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;
using namespace ocudu::app_services;

pcap_service::pcap_service(const pcap_service_dependencies& dependencies) :
  signal_source(dependencies.signal_source), logger(dependencies.logger)
{
}

pcap_service::~pcap_service()
{
  logger.info("Closing PCAP files...");
  close();
  logger.info("PCAP files successfully closed.");
  // Detach the handed-out proxies before the slots are destroyed, so references held by the components
  // stay valid no-ops instead of dangling.
  reset();
}

pcap_slot_base&
pcap_service::activate_slot(slot_entry& entry, bool enabled, const std::string& filename, task_executor* exec)
{
  entry.enabled = enabled;
  entry.active  = true;
  entry.slot->instantiate(enabled, filename, exec);
  pcap_slot_base* sink = entry.slot.get();
  entry.sig_handler    = std::make_unique<signal_observer>(signal_source, [sink]() { sink->flush_sink(); });
  return *entry.slot;
}

pcap_slot_base& pcap_service::register_shared_pcap_slot(const std::string&              name,
                                                        bool                            enabled,
                                                        const std::string&              filename,
                                                        const std::string&              variant,
                                                        std::unique_ptr<pcap_slot_base> slot,
                                                        task_executor*                  exec)
{
  auto [it, inserted] = shared_pcap_slots.try_emplace(name);

  if (inserted) {
    // First registration: install the caller's slot.
    slot_entry& entry = it->second;
    entry.filename    = filename;
    entry.variant     = variant;
    entry.slot        = std::move(slot);
    return activate_slot(entry, enabled, filename, exec);
  }

  slot_entry& existing = it->second;
  if (!existing.active) {
    // Fresh re-registration after reset(): the handed-out proxies of the existing slot are still alive (they
    // only became no-ops), so re-activate that slot instead of replacing it. The newly passed slot carries the
    // same factory in practice and is discarded.
    existing.filename = filename;
    existing.variant  = variant;
    return activate_slot(existing, enabled, filename, exec);
  }

  if (enabled && !existing.enabled) {
    // Priority to the enabled state over the registration order (see register_shared_pcap_slot).
    logger.info("PCAP '{}' was previously registered disabled; enabling it with filename '{}'.", name, filename);
    existing.sig_handler.reset();
    existing.slot->upgrade(filename, exec);
    existing.enabled     = true;
    existing.filename    = filename;
    existing.variant     = variant;
    pcap_slot_base* sink = existing.slot.get();
    existing.sig_handler = std::make_unique<signal_observer>(signal_source, [sink]() { sink->flush_sink(); });
    return *existing.slot;
  }

  if (enabled && existing.filename != filename) {
    logger.warning(
        "PCAP '{}' registered with filename '{}' but another component requested filename '{}'. Using the first.",
        name,
        existing.filename,
        filename);
  }
  if (enabled && !existing.variant.empty() && existing.variant != variant) {
    logger.warning("PCAP '{}' registered with '{}' but another component requested '{}'. Using the first.",
                   name,
                   existing.variant,
                   variant);
  }
  return *existing.slot;
}

pcap_slot_base& pcap_service::register_unique_pcap_slot(bool                            enabled,
                                                        const std::string&              filename,
                                                        std::unique_ptr<pcap_slot_base> slot,
                                                        task_executor*                  exec)
{
  // Unique slots are never deduplicated: each call creates a new instance.
  slot_entry& entry = unique_pcap_slots.emplace_back();
  entry.filename    = filename;
  entry.slot        = std::move(slot);
  return activate_slot(entry, enabled, filename, exec);
}

void pcap_service::close()
{
  for (auto& [name, entry] : shared_pcap_slots) {
    if (entry.slot != nullptr) {
      entry.slot->close_sink();
    }
  }
  for (auto& entry : unique_pcap_slots) {
    if (entry.slot != nullptr) {
      entry.slot->close_sink();
    }
  }
}

void pcap_service::flush()
{
  for (auto& [name, entry] : shared_pcap_slots) {
    if (entry.slot != nullptr) {
      entry.slot->flush_sink();
    }
  }
  for (auto& entry : unique_pcap_slots) {
    if (entry.slot != nullptr) {
      entry.slot->flush_sink();
    }
  }
}

void pcap_service::reset()
{
  // Destroy signal observers BEFORE deactivating the slots, so they detach from the dispatcher while the
  // sinks still exist. The slot objects themselves stay alive for the manager's lifetime: the proxies handed
  // out by the registering components remain valid but become no-ops, and a later registration under the same
  // name re-activates the existing slot.
  for (auto& [name, entry] : shared_pcap_slots) {
    entry.sig_handler.reset();
    if (entry.slot != nullptr) {
      entry.slot->deactivate();
    }
    entry.enabled = false;
    entry.active  = false;
    entry.filename.clear();
    entry.variant.clear();
  }

  for (auto& entry : unique_pcap_slots) {
    entry.sig_handler.reset();
    if (entry.slot != nullptr) {
      entry.slot->deactivate();
    }
    entry.enabled = false;
    entry.active  = false;
    entry.filename.clear();
    entry.variant.clear();
  }
}
