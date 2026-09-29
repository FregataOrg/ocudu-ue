// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/metrics/console_metrics.h"
#include "apps/services/metrics/metrics_notifier.h"
#include "apps/services/metrics/metrics_producer.h"

namespace ocudu {
namespace app_services {

/// Samples the sections once per period and publishes them with their deltas.
class console_metrics_producer final : public metrics_producer
{
public:
  console_metrics_producer(std::string name_, std::vector<metric_section> sections_, metrics_notifier& notifier_) :
    metric(std::move(name_)), sections(std::move(sections_)), notifier(notifier_)
  {
    previous.resize(sections.size());
  }

  void on_new_report_period() override
  {
    std::vector<metrics_snapshot_section> out;
    out.reserve(sections.size());

    for (std::size_t i = 0; i != sections.size(); ++i) {
      metrics_snapshot_section block{sections[i].unit, sections[i].title, {}, sections[i].unavailable};
      if (not block.unavailable.empty()) {
        // Nothing feeds this section, so there is nothing to sample and nothing to compare against.
        out.push_back(std::move(block));
        continue;
      }

      const std::vector<console_metric> sampled = sections[i].sample();
      block.rows.reserve(sampled.size());

      // Matched by position, not label: a section's metric list is fixed at registration.
      for (std::size_t j = 0; j != sampled.size(); ++j) {
        const uint64_t was = j < previous[i].size() ? previous[i][j] : sampled[j].value;
        block.rows.push_back({sampled[j].label,
                              sampled[j].value,
                              static_cast<int64_t>(sampled[j].value) - static_cast<int64_t>(was),
                              sampled[j].type});
      }

      previous[i].clear();
      for (const console_metric& metric_value : sampled) {
        previous[i].push_back(metric_value.value);
      }
      out.push_back(std::move(block));
    }

    // Published synchronously: the set is passed by reference and lives only for this call.
    const console_metrics_set metrics{metric, std::move(out)};
    notifier.on_new_metric(metrics);
  }

private:
  std::string                        metric;
  std::vector<metric_section>        sections;
  metrics_notifier&                  notifier;
  std::vector<std::vector<uint64_t>> previous;
};

} // namespace app_services
} // namespace ocudu
