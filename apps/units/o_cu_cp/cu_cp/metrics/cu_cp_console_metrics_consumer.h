// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/metrics/metrics_consumer.h"
#include "ocudu/ran/gnb_du_id.h"
#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace ocudu {

/// \brief Latches the scalars from each CU-CP metrics report, for the metric sections to read.
///
/// The sections are sampled on the metrics executor and must not reach into the CU-CP. Reducing each
/// report to atomics as it passes gives them the read \ref app_services::metric_section requires.
class cu_cp_console_metrics_consumer_impl : public app_services::metrics_consumer
{
public:
  /// \param rrc_metrics_enabled whether the CU-CP fills the UE and DU parts of its report.
  /// \param ngap_metrics_enabled whether it fills the NGAP part.
  cu_cp_console_metrics_consumer_impl(bool rrc_metrics_enabled, bool ngap_metrics_enabled) :
    rrc_enabled(rrc_metrics_enabled), ngap_enabled(ngap_metrics_enabled)
  {
  }

  // See interface for documentation.
  void handle_metric(const app_services::metrics_set& metric) override;

  /// The sections to register with a console metrics service.
  std::vector<app_services::metric_section> sections() const;

private:
  /// Which parts of the report the CU-CP fills.
  bool rrc_enabled;
  bool ngap_enabled;

  std::atomic<uint64_t> ues{0};
  std::atomic<uint64_t> ues_rrc_connected{0};
  std::atomic<uint64_t> ues_rrc_inactive{0};
  std::atomic<uint64_t> dus{0};
  std::atomic<uint64_t> cells{0};
  std::atomic<uint64_t> amfs{0};
  std::atomic<uint64_t> amfs_connected{0};
  std::atomic<uint64_t> rrc_attempted{0};
  std::atomic<uint64_t> rrc_successful{0};
  std::atomic<uint64_t> rrc_failed{0};
  std::atomic<uint64_t> ho_preparations{0};
  std::atomic<uint64_t> ho_preparations_ok{0};
  std::atomic<uint64_t> ho_executions{0};
  std::atomic<uint64_t> ho_executions_ok{0};

  /// One DU's establishment totals as last seen, for turning its report into a rise.
  struct du_establishments {
    uint64_t attempted  = 0;
    uint64_t successful = 0;
    uint64_t failed     = 0;
  };

  /// \brief What each DU had reported by the previous period, kept after it disconnects.
  ///
  /// The establishment metrics are per-DU and a report carries only the DUs attached now, so
  /// summing it drops when one leaves. Accumulating each DU's rise keeps the totals whole, and a DU
  /// whose metrics restart below what it last reported contributes all of them afresh. Touched on
  /// the metrics executor alone.
  std::map<gnb_du_id_t, du_establishments> last_seen;
};

} // namespace ocudu
