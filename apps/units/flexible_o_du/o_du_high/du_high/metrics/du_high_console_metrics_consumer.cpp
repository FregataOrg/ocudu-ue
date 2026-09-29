// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/units/flexible_o_du/o_du_high/du_high/metrics/du_high_console_metrics_consumer.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/metrics/du_metrics.h"

using namespace ocudu;
using namespace app_services;

void du_high_console_metrics_consumer_impl::handle_metric(const metrics_set& metric)
{
  const odu::du_metrics_report& report = static_cast<const du_metrics_impl&>(metric).get_report();
  if (not report.mac.has_value()) {
    return;
  }

  uint64_t nof_ues     = 0;
  uint64_t preambles   = 0;
  uint64_t msg3s_ok    = 0;
  uint64_t msg3s_nok   = 0;
  uint64_t dl          = 0;
  uint64_t ul          = 0;
  uint64_t no_dl_pdcch = 0;
  uint64_t no_ul_pdcch = 0;
  uint64_t no_uci      = 0;
  uint64_t errors      = 0;
  for (const scheduler_cell_metrics& cell : report.mac->sched.cells) {
    nof_ues += cell.ue_metrics.size();
    preambles += cell.total_prach_preambles;
    msg3s_ok += cell.nof_msg3_ok;
    msg3s_nok += cell.nof_msg3_nok;
    dl += cell.dl_grants_count;
    ul += cell.ul_grants_count;
    no_dl_pdcch += cell.failed_dl_pdcch;
    no_ul_pdcch += cell.failed_ul_pdcch;
    no_uci += cell.nof_failed_uci_allocs;
    errors += cell.nof_error_indications;
  }

  // Cells and UEs are what the DU serves now; the rest is what it did in the period, so it adds up.
  cells.store(report.mac->sched.cells.size(), std::memory_order_relaxed);
  ues.store(nof_ues, std::memory_order_relaxed);
  prach_preambles.fetch_add(preambles, std::memory_order_relaxed);
  msg3_ok.fetch_add(msg3s_ok, std::memory_order_relaxed);
  msg3_failed.fetch_add(msg3s_nok, std::memory_order_relaxed);
  dl_grants.fetch_add(dl, std::memory_order_relaxed);
  ul_grants.fetch_add(ul, std::memory_order_relaxed);
  failed_dl_pdcch.fetch_add(no_dl_pdcch, std::memory_order_relaxed);
  failed_ul_pdcch.fetch_add(no_ul_pdcch, std::memory_order_relaxed);
  failed_uci.fetch_add(no_uci, std::memory_order_relaxed);
  error_indications.fetch_add(errors, std::memory_order_relaxed);
}

std::vector<metric_section> du_high_console_metrics_consumer_impl::sections() const
{
  const auto read = [](const std::atomic<uint64_t>& metric_value) {
    return metric_value.load(std::memory_order_relaxed);
  };

  // Every section below reads the scheduler part of the report, which the DU leaves empty unless the
  // layer is on. Naming the setting is what an operator needs to act on it.
  const std::string sched_off = sched_enabled ? std::string() : "not measured: metrics.layers.enable_sched is disabled";

  return {
      {"du",
       "DU cells",
       [this, read]() { return std::vector<console_metric>{{"served", read(cells)}, {"UEs scheduled", read(ues)}}; },
       sched_off},
      {"du",
       "Random access",
       [this, read]() {
         return std::vector<console_metric>{
             {"preambles detected", read(prach_preambles), console_metric_type::cumulative},
             {"MSG3 successful", read(msg3_ok), console_metric_type::cumulative},
             {"MSG3 failed", read(msg3_failed), console_metric_type::cumulative}};
       },
       sched_off},
      {"du",
       "Grants",
       [this, read]() {
         return std::vector<console_metric>{{"downlink", read(dl_grants), console_metric_type::cumulative},
                                            {"uplink", read(ul_grants), console_metric_type::cumulative}};
       },
       sched_off},
      {"du",
       "Allocation failures",
       [this, read]() {
         return std::vector<console_metric>{
             {"DL PDCCH", read(failed_dl_pdcch), console_metric_type::cumulative},
             {"UL PDCCH", read(failed_ul_pdcch), console_metric_type::cumulative},
             {"UCI", read(failed_uci), console_metric_type::cumulative},
             {"error indications", read(error_indications), console_metric_type::cumulative}};
       },
       sched_off}};
}
