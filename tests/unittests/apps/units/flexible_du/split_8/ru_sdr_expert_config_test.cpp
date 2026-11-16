// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_cli11_schema.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_yaml_writer.h"
#include "ocudu/ru/sdr/ru_sdr_configuration.h"
#include "ocudu/support/config_parsers.h"
#include "CLI/CLI11.hpp"
#include <gtest/gtest.h>
#include <sstream>

using namespace ocudu;

namespace {

/// Parses the given YAML text with the SDR Radio Unit schema.
ru_sdr_unit_config parse_ru_sdr_config(const std::string& yaml_text)
{
  ru_sdr_unit_config cfg;

  CLI::App app("ru_sdr_expert_config_test");
  app.config_formatter(create_yaml_config_parser());
  app.allow_config_extras(CLI::config_extras_mode::capture);
  configure_cli11_with_ru_sdr_config_schema(app, cfg);

  std::istringstream ss(yaml_text);
  app.parse_from_stream(ss);

  return cfg;
}

/// Base SDR Radio Unit configuration.
const std::string base_yaml = "ru_sdr:\n"
                              "  device_driver: uhd\n"
                              "  srate: 23.04\n";

/// Returns the lower PHY configuration that the given SDR Radio Unit configuration translates to, for an FDD cell of
/// 20 MHz in band 3 with 15 kHz subcarrier spacing.
lower_phy_configuration translate_lower_phy_config(const ru_sdr_unit_config& cfg)
{
  flexible_o_du_ru_config::cell_config cell = {.scs             = subcarrier_spacing::kHz15,
                                               .cp              = cyclic_prefix::NORMAL,
                                               .bw              = bs_channel_bandwidth::MHz20,
                                               .nof_rx_antennas = 1,
                                               .nof_tx_antennas = 1,
                                               .dl_arfcn        = 368500,
                                               .ul_arfcn        = 349500,
                                               .freq_range      = frequency_range::FR1};

  ru_sdr_configuration ru_cfg =
      generate_ru_sdr_config(cfg, span<const flexible_o_du_ru_config::cell_config>(&cell, 1), 2, "generic");
  report_fatal_error_if_not(ru_cfg.lower_phy_config.size() == 1, "Expected one lower PHY configuration.");
  return ru_cfg.lower_phy_config.front();
}

} // namespace

TEST(ru_sdr_expert_config_test, dl_out_of_order_tx_is_disabled_by_default)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(base_yaml);
  EXPECT_FALSE(cfg.expert_cfg.lphy_dl_out_of_order_tx);
  EXPECT_FALSE(translate_lower_phy_config(cfg).dl_out_of_order_tx);
}

TEST(ru_sdr_expert_config_test, dl_out_of_order_tx_is_parsed_and_translated)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(base_yaml + "  expert_cfg:\n"
                                                           "    low_phy_dl_out_of_order_tx: true\n");
  EXPECT_TRUE(cfg.expert_cfg.lphy_dl_out_of_order_tx);
  EXPECT_TRUE(translate_lower_phy_config(cfg).dl_out_of_order_tx);
}

TEST(ru_sdr_expert_config_test, dl_out_of_order_tx_yaml_writer_round_trip)
{
  for (bool value : {false, true}) {
    ru_sdr_unit_config cfg                 = parse_ru_sdr_config(base_yaml);
    cfg.expert_cfg.lphy_dl_out_of_order_tx = value;

    YAML::Node node;
    fill_ru_sdr_config_in_yaml_schema(node, cfg);
    std::stringstream yaml_text;
    yaml_text << node;

    EXPECT_EQ(parse_ru_sdr_config(yaml_text.str()).expert_cfg.lphy_dl_out_of_order_tx, value);
  }
}
