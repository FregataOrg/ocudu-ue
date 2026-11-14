// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/lower/lower_phy_factory.h"
#include <memory>

namespace ocudu {

class task_executor;
struct lower_phy_configuration;

/// \brief Creates the lower physical layer factory of the SDR Radio Unit.
///
/// The library that defines this function is selected at build time through the \c OCUDU_LOWER_PHY_FACTORY_LIBRARY
/// property of the \c ocudu_ru_sdr target.
///
/// \param[in] config               Lower physical layer configuration.
/// \param[in] prach_async_executor Asynchronous PRACH processing executor.
/// \return A valid lower physical layer factory.
std::shared_ptr<lower_phy_factory> create_ru_sdr_lower_phy_factory(const lower_phy_configuration& config,
                                                                   task_executor&                 prach_async_executor);

} // namespace ocudu
