// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "scheduler_metrics_consumers.h"
#include "apps/helpers/metrics/schema/du_high/scheduler_schema.h"
#include "apps/helpers/metrics/schema/log_renderer.h"
#include "ocudu/support/engineering_notation.h"
#include "ocudu/support/format/custom_formattable.h"
#include "ocudu/support/format/fmt_to_c_str.h"
#include <cstdio>

using namespace ocudu;
using namespace app_helpers;

static void print_sched_header()
{
  fmt::print("\n");
  fmt::print(
      "          "
      "|--------------------DL---------------------|-------------------------------UL-----------------------------\n");
  fmt::print(" pci rnti | cqi  ri  mcs  brate   ok  nok  (%)  dl_bs | pusch  rsrp  ri  mcs  brate   ok  nok  (%)    "
             "bsr     ta  phr\n");
}

void scheduler_cell_metrics_consumer_stdout::handle_metric(const scheduler_metrics_report& report)
{
  if (report.cells.empty()) {
    return;
  }

  for (const auto& cell : report.cells) {
    if (not cell.report_ue_metrics or cell.ue_metrics.empty()) {
      continue;
    }

    if (cell.ue_metrics.size() > MAX_NOF_STDOUT_METRIC_LINES_WITHOUT_HEADER) {
      print_sched_header();
    } else if (++nof_lines > MAX_NOF_STDOUT_METRIC_LINES_WITHOUT_HEADER && !cell.ue_metrics.empty()) {
      nof_lines = 0;
      print_sched_header();
    }

    for (const auto& ue : cell.ue_metrics) {
      fmt::print("{:>4}", ue.pci);
      fmt::print("{:>5x}", to_underlying(ue.rnti));

      if (ue.cqi_stats.get_nof_observations() > 0) {
        fmt::print(" | {:>3}", static_cast<unsigned>(std::round(ue.cqi_stats.get_mean())));
      } else {
        fmt::print(" | {:>3.3}", "n/a");
      }

      if (ue.dl_ri_stats.get_nof_observations() > 0) {
        fmt::print(" {:>3.1f}", ue.dl_ri_stats.get_mean());
      } else {
        fmt::print(" {:>3}", "n/a");
      }

      fmt::print("   {:>2}", static_cast<int>(ue.dl_mcs.value()));
      if (ue.dl_brate_kbps > 0) {
        fmt::print(" {:>6.6}", float_to_eng_string(ue.dl_brate_kbps * 1e3, 1, true));
      } else {
        fmt::print(" {:>6}", 0);
      }
      fmt::print(" {:>4}", ue.dl_nof_ok);
      fmt::print(" {:>4}", ue.dl_nof_nok);
      unsigned dl_total = ue.dl_nof_ok + ue.dl_nof_nok;
      if (dl_total > 0) {
        fmt::print(" {:>3}%", static_cast<int>(100.0f * ue.dl_nof_nok / dl_total));
      } else {
        fmt::print(" {:>3}%", 0);
      }
      fmt::print(" {}", scaled_fmt_integer(ue.dl_bs, true));

      fmt::print(" |");

      if (!std::isnan(ue.pusch_snr_db) && !iszero(ue.pusch_snr_db)) {
        fmt::print(" {:>5.1f}", std::clamp(ue.pusch_snr_db, -99.9f, 99.9f));
      } else {
        fmt::print(" {:>5.5}", "n/a");
      }

      if (!std::isinf(ue.pusch_rsrp_db) && !std::isnan(ue.pusch_rsrp_db)) {
        if (ue.pusch_rsrp_db >= 0.0F) {
          fmt::print(" {:>5.5}", "ovl");
        } else {
          fmt::print(" {:>5.1f}", std::clamp(ue.pusch_rsrp_db, -99.9F, 0.0F));
        }
      } else {
        fmt::print(" {:>5.5}", "n/a");
      }

      if (ue.ul_ri_stats.get_nof_observations() > 0) {
        fmt::print(" {:>3.1f}", ue.ul_ri_stats.get_mean());
      } else {
        fmt::print("   1");
      }

      fmt::print("   {:>2}", ue.ul_mcs.value());
      if (ue.ul_brate_kbps > 0) {
        fmt::print(" {:>6.6}", float_to_eng_string(ue.ul_brate_kbps * 1e3, 2, true));
      } else {
        fmt::print(" {:>6}", 0);
      }
      fmt::print(" {:>4}", ue.ul_nof_ok);
      fmt::print(" {:>4}", ue.ul_nof_nok);

      unsigned ul_total = ue.ul_nof_ok + ue.ul_nof_nok;
      if (ul_total > 0) {
        fmt::print(" {:>3}%", static_cast<int>(100.0f * ue.ul_nof_nok / ul_total));
      } else {
        fmt::print(" {:>3}%", 0);
      }
      fmt::print(" {}", scaled_fmt_integer(ue.bsr, true));
      if (ue.srs_ta_stats.get_nof_observations() > 0) {
        fmt::print(" {}", float_to_eng_string(ue.srs_ta_stats.get_mean(), 0, true));
      } else if (ue.pusch_ta_stats.get_nof_observations() > 0) {
        fmt::print(" {}", float_to_eng_string(ue.pusch_ta_stats.get_mean(), 0, true));
      } else if (ue.pucch_ta_stats.get_nof_observations() > 0) {
        fmt::print(" {}", float_to_eng_string(ue.pucch_ta_stats.get_mean(), 0, true));
      } else {
        fmt::print("    n/a");
      }
      if (ue.last_phr.has_value()) {
        fmt::print(" {:>4}", ue.last_phr.value());
      } else {
        fmt::print("  n/a");
      }

      fmt::print("\n");
    }
  }

  // stdout is fully buffered when not attached to a terminal (e.g. Docker logs); flush so tables appear on time.
  std::fflush(stdout);
}

void scheduler_cell_metrics_consumer_log::handle_metric(const scheduler_metrics_report& report)
{
  metrics_schema::render_log(
      metrics_schema::scheduler_schema(), report, &log_chan, [](void* ctx, std::string_view line) {
        (*static_cast<ocudulog::log_channel*>(ctx))("{}", line);
      });
}

void scheduler_cell_metrics_consumer_e2::handle_metric(const scheduler_metrics_report& report)
{
  for (const auto& cell : report.cells) {
    notifier.report_metrics(cell);
  }
}
