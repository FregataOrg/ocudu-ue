// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/units/o_cu_cp/cu_cp/metrics/cu_cp_console_metrics_consumer.h"
#include "apps/units/o_cu_cp/cu_cp/metrics/cu_cp_metrics.h"

using namespace ocudu;
using namespace app_services;

void cu_cp_console_metrics_consumer_impl::handle_metric(const metrics_set& metric)
{
  const cu_cp_metrics_report& report = static_cast<const cu_cp_metrics_impl&>(metric).get_metrics();

  uint64_t connected = 0;
  uint64_t inactive  = 0;
  for (const auto& ue : report.ues) {
    connected += (ue.rrc_connection_state == ocucp::rrc_state::connected) ? 1 : 0;
    inactive += (ue.rrc_connection_state == ocucp::rrc_state::inactive) ? 1 : 0;
  }

  // What one DU has counted since it attached. Its own metrics restart with it.
  const auto establishments_of = [](const auto& rrc) {
    du_establishments totals;
    for (unsigned i = 0, e = rrc.attempted_rrc_connection_establishments.size(); i != e; ++i) {
      totals.attempted += rrc.attempted_rrc_connection_establishments.get_count(i);
      totals.successful += rrc.successful_rrc_connection_establishments.get_count(i);
    }
    for (unsigned i = 0, e = rrc.failed_rrc_connection_establishments.size(); i != e; ++i) {
      totals.failed += rrc.failed_rrc_connection_establishments.get_count(i);
    }
    return totals;
  };

  // A DU counting below what it last reported has restarted, so all of it is new.
  const auto rise = [](uint64_t now, uint64_t before) { return now >= before ? now - before : now; };

  uint64_t nof_cells = 0;
  for (const auto& du : report.dus) {
    nof_cells += du.cells.size();

    const du_establishments now  = establishments_of(du.rrc_metrics);
    du_establishments&      seen = last_seen[du.id];

    // Added to the running totals rather than summed over the report: a DU that disconnects leaves
    // the report, and what it established stays counted.
    rrc_attempted.fetch_add(rise(now.attempted, seen.attempted), std::memory_order_relaxed);
    rrc_successful.fetch_add(rise(now.successful, seen.successful), std::memory_order_relaxed);
    rrc_failed.fetch_add(rise(now.failed, seen.failed), std::memory_order_relaxed);

    seen = now;
  }

  uint64_t amfs_up = 0;
  for (const auto& ngap : report.ngaps) {
    amfs_up += ngap.connected ? 1 : 0;
  }

  ues.store(report.ues.size(), std::memory_order_relaxed);
  ues_rrc_connected.store(connected, std::memory_order_relaxed);
  ues_rrc_inactive.store(inactive, std::memory_order_relaxed);
  dus.store(report.dus.size(), std::memory_order_relaxed);
  cells.store(nof_cells, std::memory_order_relaxed);
  amfs.store(report.ngaps.size(), std::memory_order_relaxed);
  amfs_connected.store(amfs_up, std::memory_order_relaxed);
  ho_preparations.store(report.mobility.nof_handover_preparations_requested, std::memory_order_relaxed);
  ho_preparations_ok.store(report.mobility.nof_successful_handover_preparations, std::memory_order_relaxed);
  ho_executions.store(report.mobility.nof_handover_executions_requested, std::memory_order_relaxed);
  ho_executions_ok.store(report.mobility.nof_successful_handover_executions, std::memory_order_relaxed);
}

std::vector<metric_section> cu_cp_console_metrics_consumer_impl::sections() const
{
  const auto read = [](const std::atomic<uint64_t>& metric_value) {
    return metric_value.load(std::memory_order_relaxed);
  };

  // The CU-CP returns these parts of its report empty unless the layer is on, and a zero would read
  // as nothing connected. Naming the setting is what an operator needs to act on it.
  const std::string rrc_off  = rrc_enabled ? std::string() : "not measured: metrics.layers.enable_rrc is disabled";
  const std::string ngap_off = ngap_enabled ? std::string() : "not measured: metrics.layers.enable_ngap is disabled";

  // Handovers come from the mobility part, which the CU-CP always fills.
  return {
      {"cu-cp",
       "UEs",
       [this, read]() {
         return std::vector<console_metric>{{"connected", read(ues)},
                                            {"RRC connected", read(ues_rrc_connected)},
                                            {"RRC inactive", read(ues_rrc_inactive)}};
       },
       rrc_off},
      {"cu-cp",
       "DUs",
       [this, read]() { return std::vector<console_metric>{{"connected", read(dus)}, {"cells served", read(cells)}}; },
       rrc_off},
      {"cu-cp",
       "AMFs",
       [this, read]() {
         return std::vector<console_metric>{{"configured", read(amfs)}, {"connected", read(amfs_connected)}};
       },
       ngap_off},
      {"cu-cp",
       "RRC connections",
       [this, read]() {
         return std::vector<console_metric>{{"attempted", read(rrc_attempted), console_metric_type::cumulative},
                                            {"successful", read(rrc_successful), console_metric_type::cumulative},
                                            {"failed", read(rrc_failed), console_metric_type::cumulative}};
       },
       rrc_off},
      {"cu-cp", "Handovers", [this, read]() {
         return std::vector<console_metric>{
             {"preparations requested", read(ho_preparations), console_metric_type::cumulative},
             {"preparations successful", read(ho_preparations_ok), console_metric_type::cumulative},
             {"executions requested", read(ho_executions), console_metric_type::cumulative},
             {"executions successful", read(ho_executions_ok), console_metric_type::cumulative}};
       }}};
}
