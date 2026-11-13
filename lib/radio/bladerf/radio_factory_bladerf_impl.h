// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_config_bladerf_validator.h"
#include "ocudu/radio/radio_factory.h"

namespace ocudu {

/// bladeRF radio factory.
class radio_factory_bladerf_impl : public radio_factory
{
public:
  // See the radio_factory interface for documentation.
  const radio_configuration::validator& get_configuration_validator() const override { return config_validator; }

  // See the radio_factory interface for documentation.
  std::unique_ptr<radio_session> create(const radio_configuration::radio& config,
                                        task_executor&                    async_task_executor,
                                        radio_event_notifier&             notifier) override;

private:
  /// Configuration validator.
  radio_config_bladerf_config_validator config_validator;
};

} // namespace ocudu
