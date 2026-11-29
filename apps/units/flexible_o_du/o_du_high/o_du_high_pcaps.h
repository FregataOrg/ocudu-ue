// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/pcap/pcap_service.h"
#include "apps/services/worker_manager/pcap_executor_mapper.h"
#include "o_du_high_pcap_slots.h"
#include "o_du_high_unit_config.h"
#include "ocudu/support/error_handling.h"

namespace ocudu {

/// \brief DU PCAPs created through the centralized PCAP manager.
///
/// The DLT members are manager-owned late-binding proxies, stable for the manager's lifetime and no-ops after
/// reset(). The MAC/RLC members are stable proxies owned by DU PCAP slots registered in the manager. The struct
/// is DU specific: a CU application is not exposed to the MAC/RLC PCAP types.
struct o_du_high_pcaps {
  app_services::dlt_pcap_proxy* f1ap = nullptr;
  app_services::dlt_pcap_proxy* f1u  = nullptr;
  app_services::dlt_pcap_proxy* e2ap = nullptr;
  mac_pcap*                     mac  = nullptr;
  rlc_pcap*                     rlc  = nullptr;
};

/// \brief Creates all the DU PCAPs from the given DU-high unit config through the centralized PCAP manager.
///
/// F1AP/F1-U are shared with the CU-CP/CU-UP; the manager deduplicates them with the priority rules of
/// pcap_service::register_shared_pcap_slot. E2AP is created per-unit. Every sink is created through a DU-owned
/// pcap slot (\ref app_services::dlt_pcap_slot / \ref mac_pcap_slot / \ref rlc_pcap_slot) registered in the
/// manager, so the PCAP service stays independent of the DU PCAP types while the manager still drives their
/// lifecycle.
///
/// \remark The manager holds a single MAC/RLC PCAP entry: in a process hosting several DU-high units the sinks
/// are shared, subject to the enabled-over-creation-order and first-filename-wins rules of the manager.
///
/// \param config DU-high unit config.
/// \param mngr Centralized PCAP manager that owns the created sinks.
/// \param exec_mapper DU PCAP executor mapper.
/// \return The created DU PCAPs (f1ap, f1u, e2ap, mac, rlc).
inline o_du_high_pcaps create_du_pcaps(const o_du_high_unit_config& config,
                                       app_services::pcap_service&  mngr,
                                       du_pcap_executor_mapper&     exec_mapper)
{
  const auto& pcap_cfg = config.du_high_cfg.config.pcaps;

  if (pcap_cfg.mac.type != "dlt" && pcap_cfg.mac.type != "udp") {
    report_error("Invalid type for MAC PCAP. type={}", pcap_cfg.mac.type);
  }
  const auto mac_type = pcap_cfg.mac.type == "dlt" ? mac_pcap_type::dlt : mac_pcap_type::udp;

  auto mac_slot_impl = std::make_unique<mac_pcap_slot>(mac_type);
  // On deduplication (several DU-high units in one process) the manager discards the new slot and returns the
  // registered one; the cast is safe by construction, as the "mac" name is only ever registered with a
  // mac_pcap_slot.
  mac_pcap_slot& mac_slot = static_cast<mac_pcap_slot&>(
      mngr.register_shared_pcap_slot("mac",
                                     pcap_cfg.mac.enabled,
                                     pcap_cfg.mac.filename,
                                     pcap_cfg.mac.type,
                                     std::move(mac_slot_impl),
                                     pcap_cfg.mac.enabled ? &exec_mapper.get_mac_executor() : nullptr));

  if (pcap_cfg.rlc.rb_type != "all" && pcap_cfg.rlc.rb_type != "srb" && pcap_cfg.rlc.rb_type != "drb") {
    report_error("Invalid rb_type for RLC PCAP. rb_type={}", pcap_cfg.rlc.rb_type);
  }
  auto rlc_slot_impl = std::make_unique<rlc_pcap_slot>(pcap_cfg.rlc.rb_type != "drb", pcap_cfg.rlc.rb_type != "srb");
  // See the MAC slot above: the cast retrieves the registered slot on deduplication.
  rlc_pcap_slot& rlc_slot = static_cast<rlc_pcap_slot&>(
      mngr.register_shared_pcap_slot("rlc",
                                     pcap_cfg.rlc.enabled,
                                     pcap_cfg.rlc.filename,
                                     pcap_cfg.rlc.rb_type,
                                     std::move(rlc_slot_impl),
                                     pcap_cfg.rlc.enabled ? &exec_mapper.get_rlc_executor() : nullptr));

  auto f1ap_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_f1ap_pcap);
  // F1AP is shared with the CU-CP: deduplicated with the priority rules of the manager.
  auto& f1ap_slot = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_shared_pcap_slot("f1ap",
                                     pcap_cfg.f1ap.enabled,
                                     pcap_cfg.f1ap.filename,
                                     "",
                                     std::move(f1ap_slot_impl),
                                     pcap_cfg.f1ap.enabled ? &exec_mapper.get_f1ap_executor() : nullptr));

  auto f1u_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_gtpu_pcap);
  // F1-U is shared with the CU-UP: deduplicated with the priority rules of the manager.
  auto& f1u_slot = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_shared_pcap_slot("f1u",
                                     pcap_cfg.f1u.enabled,
                                     pcap_cfg.f1u.filename,
                                     "",
                                     std::move(f1u_slot_impl),
                                     pcap_cfg.f1u.enabled ? &exec_mapper.get_f1u_executor() : nullptr));

  auto  e2ap_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_e2ap_pcap);
  auto& e2ap_slot      = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_unique_pcap_slot(config.e2_cfg.pcaps.enabled,
                                     config.e2_cfg.pcaps.filename,
                                     std::move(e2ap_slot_impl),
                                     config.e2_cfg.pcaps.enabled ? &exec_mapper.get_e2ap_executor() : nullptr));

  return o_du_high_pcaps{.f1ap = &f1ap_slot.proxy(),
                         .f1u  = &f1u_slot.proxy(),
                         .e2ap = &e2ap_slot.proxy(),
                         // MAC/RLC are consumed by the DU through late-binding proxy references.
                         .mac = &mac_slot.proxy(),
                         .rlc = &rlc_slot.proxy()};
}

} // namespace ocudu
