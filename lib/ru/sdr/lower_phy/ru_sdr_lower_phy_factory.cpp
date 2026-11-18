// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ru/sdr/ru_sdr_lower_phy_factory.h"
#include "ocudu/phy/generic_functions/generic_functions_factories.h"
#include "ocudu/phy/lower/lower_phy_configuration.h"
#include "ocudu/phy/lower/modulation/modulation_factories.h"
#include "ocudu/phy/lower/processors/downlink/downlink_processor_factories.h"
#include "ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_factories.h"
#include "ocudu/phy/lower/processors/uplink/prach/prach_processor_factories.h"
#include "ocudu/phy/lower/processors/uplink/puxch/puxch_processor_factories.h"
#include "ocudu/phy/lower/processors/uplink/uplink_processor_factories.h"
#include "ocudu/ran/antenna_topology.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ran/frequency_range.h"
#include "ocudu/support/error_handling.h"

using namespace ocudu;

std::shared_ptr<lower_phy_factory> ocudu::create_ru_sdr_lower_phy_factory(const lower_phy_configuration& config,
                                                                          task_executor& prach_async_executor)
{
  // Deduce frequency range from the subcarrier spacing.
  frequency_range fr = frequency_range::FR1;
  if (config.scs > subcarrier_spacing::kHz60) {
    fr = frequency_range::FR2;
  }

  // Deduce the number of transmit ports from the antenna topology.
  unsigned nof_tx_ports = get_total_nof_ports(config.tx_ant_topology);

  // Create DFT factory.
  report_fatal_error_if_not(!config.dft_processor_type.empty(), "Lower PHY DFT processor type is not set.");
  std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory(config.dft_processor_type);
  report_fatal_error_if_not(
      dft_factory, "Failed to create lower PHY DFT factory of type '{}'.", config.dft_processor_type);

  // Create OFDM modulator factory.
  ofdm_factory_generic_configuration      ofdm_common_config = {.dft_factory = dft_factory};
  std::shared_ptr<ofdm_modulator_factory> modulator_factory = create_ofdm_modulator_factory_generic(ofdm_common_config);
  report_fatal_error_if_not(modulator_factory, "Failed to create OFDM modulator factory.");

  // Wrap the OFDM modulator factory with a pool factory.
  modulator_factory =
      create_ofdm_modulator_pool_factory(std::move(modulator_factory), MAX_NSYMB_PER_SLOT * nof_tx_ports);
  report_fatal_error_if_not(modulator_factory, "Failed to create OFDM modulator pool factory.");

  // Create OFDM demodulator factory.
  std::shared_ptr<ofdm_demodulator_factory> demodulator_factory =
      create_ofdm_demodulator_factory_generic(ofdm_common_config);
  report_fatal_error_if_not(demodulator_factory, "Failed to create OFDM demodulator factory.");

  // Wrap the OFDM demodulator factory with a pool factory.
  demodulator_factory =
      create_ofdm_demodulator_pool_factory(std::move(demodulator_factory), MAX_NSYMB_PER_SLOT * config.nof_rx_ports);
  report_fatal_error_if_not(demodulator_factory, "Failed to create OFDM demodulator pool factory.");

  // Create OFDM PRACH demodulator factory.
  std::shared_ptr<ofdm_prach_demodulator_factory> prach_demodulator_factory =
      create_ofdm_prach_demodulator_factory_sw(dft_factory, config.srate, fr);
  report_fatal_error_if_not(prach_demodulator_factory, "Failed to create PRACH demodulator factory.");

  // Create PDxCH processor factory.
  std::shared_ptr<pdxch_processor_factory> pdxch_proc_factory =
      create_pdxch_processor_factory_sw(modulator_factory, config.gain_backoff_dB);
  report_fatal_error_if_not(pdxch_proc_factory, "Failed to create PDxCH processor factory.");

  // Create PRACH processor factory.
  std::shared_ptr<prach_processor_factory> prach_proc_factory =
      create_prach_processor_factory_sw(prach_demodulator_factory,
                                        prach_async_executor,
                                        config.srate,
                                        config.nof_rx_ports,
                                        config.max_nof_prach_concurrent_requests);
  report_fatal_error_if_not(prach_proc_factory, "Failed to create PRACH processor factory.");

  // Create PUxCH processor factory.
  std::shared_ptr<puxch_processor_factory> puxch_proc_factory = create_puxch_processor_factory_sw(demodulator_factory);
  report_fatal_error_if_not(puxch_proc_factory, "Failed to create PUxCH processor factory.");

  // Create Downlink processor factory.
  std::shared_ptr<lower_phy_downlink_processor_factory> downlink_proc_factory =
      create_downlink_processor_factory_sw(pdxch_proc_factory);
  report_fatal_error_if_not(downlink_proc_factory, "Failed to create downlink processor factory.");

  // Create Uplink processor factory.
  std::shared_ptr<lower_phy_uplink_processor_factory> uplink_proc_factory =
      create_uplink_processor_factory_sw(prach_proc_factory, puxch_proc_factory);
  report_fatal_error_if_not(uplink_proc_factory, "Failed to create uplink processor factory.");

  return create_lower_phy_factory_sw(downlink_proc_factory, uplink_proc_factory);
}

void ocudu::register_ru_sdr_lower_phy_cli11_schema(CLI::App& /* app */, ru_sdr_unit_config& /* ru_sdr_cfg */)
{
  // The OCUDU lower PHY has no configuration of its own.
}

std::unique_ptr<radio_factory> ocudu::decorate_ru_sdr_radio_factory(std::unique_ptr<radio_factory> base)
{
  // The OCUDU lower PHY uses the radio as it is.
  return base;
}
