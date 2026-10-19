// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/metrics/metrics_consumer.h"
#include <atomic>
#include <vector>

namespace ocudu {

/// \brief Latches the scalars from each DU metrics report, for the metric sections to read.
///
/// The sections are sampled on the metrics executor and must not reach into the DU. Reducing each
/// report to atomics as it passes gives them the read \ref app_services::metric_section requires.
///
/// \note The scheduler reports per period, not since start, so the totals here are accumulated from
/// the moment the DU starts reporting.
class du_high_console_metrics_consumer_impl : public app_services::metrics_consumer
{
public:
  /// \param scheduler_metrics_enabled whether the DU fills the scheduler part of its report, which
  /// every section here reads.
  explicit du_high_console_metrics_consumer_impl(bool scheduler_metrics_enabled) :
    sched_enabled(scheduler_metrics_enabled)
  {
  }

  // See interface for documentation.
  void handle_metric(const app_services::metrics_set& metric) override;

  /// The sections to register with a console metrics service.
  std::vector<app_services::metric_section> sections() const;

private:
  /// Whether the DU fills the scheduler part of its report.
  bool sched_enabled;

  std::atomic<uint64_t> cells{0};
  std::atomic<uint64_t> ues{0};
  std::atomic<uint64_t> prach_preambles{0};
  std::atomic<uint64_t> msg3_ok{0};
  std::atomic<uint64_t> msg3_failed{0};
  std::atomic<uint64_t> dl_grants{0};
  std::atomic<uint64_t> ul_grants{0};
  std::atomic<uint64_t> failed_dl_pdcch{0};
  std::atomic<uint64_t> failed_ul_pdcch{0};
  std::atomic<uint64_t> failed_uci{0};
  std::atomic<uint64_t> error_indications{0};
};

} // namespace ocudu
