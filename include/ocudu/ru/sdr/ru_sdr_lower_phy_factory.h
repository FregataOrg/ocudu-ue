// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/phy/lower/lower_phy_factory.h"
#include "ocudu/radio/radio_factory.h"
#include <memory>

namespace CLI {
class App;
} // namespace CLI

namespace ocudu {

class task_executor;
struct lower_phy_configuration;
struct ru_sdr_unit_config;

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

/// \brief Registers the application configuration of the lower physical layer of the SDR Radio Unit.
///
/// Lets the library selected through the \c OCUDU_LOWER_PHY_FACTORY_LIBRARY property of the \c ocudu_ru_sdr target add
/// its own configuration sections to the application. The SDR Radio Unit schema calls it after registering its own
/// sections.
///
/// \param[in] app        Application, where the library adds its sections.
/// \param[in] ru_sdr_cfg SDR Radio Unit application configuration. It is parsed after the call, and it must outlive the
///                       lower physical layer factories that the library creates.
void register_ru_sdr_lower_phy_cli11_schema(CLI::App& app, ru_sdr_unit_config& ru_sdr_cfg);

/// \brief Decorates the radio factory of the SDR Radio Unit for the selected lower physical layer.
///
/// Lets the library selected through the \c OCUDU_LOWER_PHY_FACTORY_LIBRARY property of the \c ocudu_ru_sdr target wrap
/// the radio factory, for example to provide radio capabilities that its lower physical layer uses. The SDR Radio Unit
/// calls it before adding its own radio decorators.
///
/// \param[in] base Radio factory of the device driver.
/// \return The radio factory to use, which can be \c base itself.
std::unique_ptr<radio_factory> decorate_ru_sdr_radio_factory(std::unique_ptr<radio_factory> base);

} // namespace ocudu
