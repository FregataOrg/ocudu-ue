// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/pcap/pcap_service.h"
#include "apps/services/worker_manager/pcap_executor_mapper.h"
#include "o_cu_up_unit_config.h"

namespace ocudu {

/// \brief CU-UP PCAPs created through the centralized PCAP manager.
///
/// All members are manager-owned late-binding proxies, stable for the manager's lifetime and no-ops after
/// reset(). The struct is CU-UP specific: the application is not exposed to PCAP types of other units.
struct o_cu_up_pcaps {
  app_services::dlt_pcap_proxy* ngu  = nullptr;
  app_services::dlt_pcap_proxy* xnu  = nullptr;
  app_services::dlt_pcap_proxy* e1ap = nullptr;
  app_services::dlt_pcap_proxy* f1u  = nullptr;
  app_services::dlt_pcap_proxy* e2ap = nullptr;
};

/// \brief Registers a shared DLT PCAP slot under the given name and returns its stable proxy.
///
/// On deduplication the manager discards the new slot and returns the registered one; the cast is safe by
/// construction, as each name is only ever registered with a dlt_pcap_slot.
inline app_services::dlt_pcap_proxy& register_cu_up_dlt_pcap_slot(app_services::pcap_service&             mngr,
                                                                  const std::string&                      name,
                                                                  const std::string&                      filename,
                                                                  bool                                    enabled,
                                                                  task_executor*                          exec,
                                                                  app_services::dlt_pcap_slot::factory_fn factory)
{
  auto  slot_impl = std::make_unique<app_services::dlt_pcap_slot>(factory);
  auto& slot      = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_shared_pcap_slot(name, enabled, filename, "", std::move(slot_impl), exec));
  return slot.proxy();
}

/// \brief Creates all the CU-UP PCAPs from the given unit config through the centralized PCAP manager.
///
/// F1-U is shared with the DU and E1AP with the CU-CP; the manager deduplicates them with the priority rules
/// of pcap_service::register_shared_pcap_slot. E2AP is created per-unit. Xn-U has no writer configuration yet
/// and stays a null sink.
///
/// \param unit_cfg CU-UP unit config.
/// \param mngr Centralized PCAP manager that owns the created sinks.
/// \param exec_mapper CU-UP PCAP executor mapper.
/// \return The created CU-UP PCAPs (ngu, xnu, e1ap, f1u, e2ap).
inline o_cu_up_pcaps create_cu_up_pcaps(const o_cu_up_unit_config&  unit_cfg,
                                        app_services::pcap_service& mngr,
                                        cu_up_pcap_executor_mapper& exec_mapper)
{
  const auto& cu_pcaps = unit_cfg.cu_up_cfg.pcap_cfg;

  auto  e2ap_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_e2ap_pcap);
  auto& e2ap_slot      = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_unique_pcap_slot(unit_cfg.e2_cfg.pcaps.enabled,
                                     unit_cfg.e2_cfg.pcaps.filename,
                                     std::move(e2ap_slot_impl),
                                     unit_cfg.e2_cfg.pcaps.enabled ? &exec_mapper.get_e2ap_executor() : nullptr));

  auto  xnu_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_gtpu_pcap);
  auto& xnu_slot      = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_unique_pcap_slot(false, "xnu_null_sink", std::move(xnu_slot_impl), nullptr));

  return o_cu_up_pcaps{
      // NG-U (GTP-U).
      .ngu = &register_cu_up_dlt_pcap_slot(mngr,
                                           "ngu",
                                           cu_pcaps.ngu.filename,
                                           cu_pcaps.ngu.enabled,
                                           cu_pcaps.ngu.enabled ? &exec_mapper.get_ngu_executor() : nullptr,
                                           create_gtpu_pcap),
      // Xn-U has no writer configuration yet: a disabled slot yields the null sink.
      .xnu = &xnu_slot.proxy(),
      // E1AP is shared with the CU-CP: deduplicated with the priority rules of the manager.
      .e1ap = &register_cu_up_dlt_pcap_slot(mngr,
                                            "e1ap",
                                            cu_pcaps.e1ap.filename,
                                            cu_pcaps.e1ap.enabled,
                                            cu_pcaps.e1ap.enabled ? &exec_mapper.get_e1ap_executor() : nullptr,
                                            create_e1ap_pcap),
      // F1-U is shared with the DU: deduplicated with the priority rules of the manager.
      .f1u  = &register_cu_up_dlt_pcap_slot(mngr,
                                           "f1u",
                                           cu_pcaps.f1u.filename,
                                           cu_pcaps.f1u.enabled,
                                           cu_pcaps.f1u.enabled ? &exec_mapper.get_f1u_executor() : nullptr,
                                           create_gtpu_pcap),
      .e2ap = &e2ap_slot.proxy()};
}

} // namespace ocudu
