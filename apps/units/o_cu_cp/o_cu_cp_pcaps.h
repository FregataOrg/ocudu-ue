// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/pcap/pcap_service.h"
#include "apps/services/worker_manager/pcap_executor_mapper.h"
#include "o_cu_cp_unit_config.h"

namespace ocudu {

/// \brief CU-CP PCAPs created through the centralized PCAP manager.
///
/// All members are manager-owned late-binding proxies, stable for the manager's lifetime and no-ops after
/// reset(). The struct is CU-CP specific: the application is not exposed to PCAP types of other units.
struct o_cu_cp_pcaps {
  app_services::dlt_pcap_proxy* ngap = nullptr;
  app_services::dlt_pcap_proxy* xnap = nullptr;
  app_services::dlt_pcap_proxy* e1ap = nullptr;
  app_services::dlt_pcap_proxy* f1ap = nullptr;
  app_services::dlt_pcap_proxy* e2ap = nullptr;
};

/// \brief Registers a shared DLT PCAP slot under the given name and returns its stable proxy.
///
/// On deduplication the manager discards the new slot and returns the registered one; the cast is safe by
/// construction, as each name is only ever registered with a dlt_pcap_slot.
inline app_services::dlt_pcap_proxy& register_cu_cp_dlt_pcap_slot(app_services::pcap_service&             mngr,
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

/// \brief Creates all the CU-CP PCAPs from the given unit config through the centralized PCAP manager.
///
/// Layers shared with other units (F1AP/E1AP, which in a monolithic gNB are also created by the DU/CU-UP) are
/// deduplicated by the manager with the priority rules of pcap_service::register_shared_pcap_slot. E2AP is
/// created per-unit.
///
/// \param config CU-CP unit config.
/// \param mngr Centralized PCAP manager that owns the created sinks.
/// \param exec_mapper CU-CP PCAP executor mapper.
/// \return The created CU-CP PCAPs (ngap, xnap, e1ap, f1ap, e2ap).
inline o_cu_cp_pcaps create_cu_cp_pcaps(const o_cu_cp_unit_config&  config,
                                        app_services::pcap_service& mngr,
                                        cu_cp_pcap_executor_mapper& exec_mapper)
{
  const cu_cp_unit_pcap_config& pcap_cfg = config.cucp_cfg.pcap_cfg;

  auto  e2ap_slot_impl = std::make_unique<app_services::dlt_pcap_slot>(create_e2ap_pcap);
  auto& e2ap_slot      = static_cast<app_services::dlt_pcap_slot&>(
      mngr.register_unique_pcap_slot(config.e2_cfg.pcaps.enabled,
                                     config.e2_cfg.pcaps.filename,
                                     std::move(e2ap_slot_impl),
                                     config.e2_cfg.pcaps.enabled ? &exec_mapper.get_e2ap_executor() : nullptr));

  return o_cu_cp_pcaps{
      .ngap = &register_cu_cp_dlt_pcap_slot(mngr,
                                            "ngap",
                                            pcap_cfg.ngap.filename,
                                            pcap_cfg.ngap.enabled,
                                            pcap_cfg.ngap.enabled ? &exec_mapper.get_ngap_executor() : nullptr,
                                            create_ngap_pcap),
      .xnap = &register_cu_cp_dlt_pcap_slot(mngr,
                                            "xnap",
                                            pcap_cfg.xnap.filename,
                                            pcap_cfg.xnap.enabled,
                                            pcap_cfg.xnap.enabled ? &exec_mapper.get_xnap_executor() : nullptr,
                                            create_xnap_pcap),
      // E1AP is shared with the CU-UP (monolithic gNB): deduplicated with the priority rules of the manager.
      .e1ap = &register_cu_cp_dlt_pcap_slot(mngr,
                                            "e1ap",
                                            pcap_cfg.e1ap.filename,
                                            pcap_cfg.e1ap.enabled,
                                            pcap_cfg.e1ap.enabled ? &exec_mapper.get_e1ap_executor() : nullptr,
                                            create_e1ap_pcap),
      // F1AP is shared with the DU (monolithic gNB): deduplicated with the priority rules of the manager.
      .f1ap = &register_cu_cp_dlt_pcap_slot(mngr,
                                            "f1ap",
                                            pcap_cfg.f1ap.filename,
                                            pcap_cfg.f1ap.enabled,
                                            pcap_cfg.f1ap.enabled ? &exec_mapper.get_f1ap_executor() : nullptr,
                                            create_f1ap_pcap),
      .e2ap = &e2ap_slot.proxy()};
}

} // namespace ocudu
