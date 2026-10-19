// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/console_metrics/console_metric_sections.h"
#include "apps/services/metrics/metrics_properties.h"
#include "apps/services/metrics/metrics_set.h"
#include <string>
#include <utility>
#include <vector>

namespace ocudu {
namespace app_services {

class console_metrics_properties final : public metrics_properties
{
public:
  explicit console_metrics_properties(std::string name_) : metric(std::move(name_)) {}

  std::string_view name() const override { return metric; }

private:
  std::string metric;
};

/// One period's sample of every section, with each metric's change since the period before.
class console_metrics_set final : public metrics_set
{
public:
  console_metrics_set(std::string name, std::vector<metrics_snapshot_section> sections_) :
    props(std::move(name)), sections(std::move(sections_))
  {
  }

  const metrics_properties& get_properties() const override { return props; }

  const std::vector<metrics_snapshot_section>& blocks() const { return sections; }

private:
  console_metrics_properties            props;
  std::vector<metrics_snapshot_section> sections;
};

} // namespace app_services
} // namespace ocudu
