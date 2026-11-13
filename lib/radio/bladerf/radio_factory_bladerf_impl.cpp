// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_factory_bladerf_impl.h"
#include "radio_session_bladerf_impl.h"

using namespace ocudu;

std::unique_ptr<radio_session> radio_factory_bladerf_impl::create(const radio_configuration::radio& config,
                                                                  task_executor& /* async_task_executor */,
                                                                  radio_event_notifier& notifier)
{
  if (!config_validator.is_configuration_valid(config)) {
    return nullptr;
  }

  auto session = std::make_unique<radio_session_bladerf_impl>(config, notifier);
  if (!session->is_successful()) {
    return nullptr;
  }

  return session;
}
