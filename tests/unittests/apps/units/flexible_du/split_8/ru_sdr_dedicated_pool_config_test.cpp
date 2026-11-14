// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/worker_manager/worker_manager_config.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_cli11_schema.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_translator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_validator.h"
#include "apps/units/flexible_o_du/split_8/helpers/ru_sdr_config_yaml_writer.h"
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

  CLI::App app("ru_sdr_dedicated_pool_config_test");
  app.config_formatter(create_yaml_config_parser());
  app.allow_config_extras(CLI::config_extras_mode::capture);
  configure_cli11_with_ru_sdr_config_schema(app, cfg);

  std::istringstream ss(yaml_text);
  app.parse_from_stream(ss);

  return cfg;
}

/// Base SDR Radio Unit configuration compatible with the cell of \ref make_cell().
const std::string base_yaml = "ru_sdr:\n"
                              "  device_driver: uhd\n"
                              "  srate: 23.04\n";

/// Returns a configuration with the dedicated pool profile and the given lower PHY and cell affinity sections.
std::string make_pool_yaml(const std::string& pool_section, const std::string& cell_affinities = "")
{
  return base_yaml +
         "expert_execution:\n"
         "  threads:\n"
         "    lower_phy:\n"
         "      execution_profile: dedicated_pool\n" +
         pool_section + cell_affinities;
}

/// FDD cell of 20 MHz with 15 kHz subcarrier spacing and PRACH format 0.
ru_sdr_cell_validation_config make_cell()
{
  return {.common_scs      = subcarrier_spacing::kHz15,
          .prach_format    = prach_format_type::zero,
          .preamble_info   = get_prach_preamble_long_info(prach_format_type::zero),
          .channel_bw_mhz  = bs_channel_bandwidth::MHz20,
          .dplx_mode       = duplex_mode::FDD,
          .nof_antennas_dl = 1,
          .nof_antennas_ul = 1};
}

bool validate(const ru_sdr_unit_config& cfg)
{
  std::vector<ru_sdr_cell_validation_config> cells(cfg.expert_execution_cfg.cell_affinities.size(), make_cell());
  return validate_ru_sdr_config(cfg, cells);
}

} // namespace

TEST(ru_sdr_dedicated_pool_config_test, parses_all_options)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                              "        nof_threads: 4\n"
                                                              "        backoff_period: 1\n"
                                                              "        priority: 90\n"
                                                              "        pool_mapped_executors:\n"
                                                              "          tx: true\n"
                                                              "          rx: true\n"
                                                              "          ul_alignment: true\n"
                                                              "          dl_modulation: false\n"
                                                              "          ul_demodulation: false\n"
                                                              "          prach: false\n",
                                                              "  cell_affinities:\n"
                                                              "    - ru_cpus: 2-5\n"
                                                              "      pool_cpus: 6-9\n"
                                                              "      pool_pinning: round-robin\n"));

  ASSERT_EQ(cfg.expert_execution_cfg.threads.execution_profile, lower_phy_thread_profile::dedicated_pool);
  const ru_sdr_unit_lower_phy_dedicated_pool_config& pool_cfg = cfg.expert_execution_cfg.threads.dedicated_pool;
  EXPECT_EQ(pool_cfg.nof_threads, 4);
  EXPECT_EQ(pool_cfg.backoff_period, std::chrono::microseconds{1});
  EXPECT_EQ(pool_cfg.priority, 90);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.tx);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.rx);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.ul_alignment);
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.dl_modulation);
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.ul_demodulation);
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.prach);

  ASSERT_EQ(cfg.expert_execution_cfg.cell_affinities.size(), 1);
  const ru_sdr_unit_cpu_affinities_cell_config& cell = cfg.expert_execution_cfg.cell_affinities.front();
  ASSERT_TRUE(cell.pool_cpus.has_value());
  EXPECT_EQ(cell.pool_cpus->count(), 4);
  EXPECT_TRUE(cell.pool_cpus->test(6));
  EXPECT_TRUE(cell.pool_cpus->test(9));
  ASSERT_TRUE(cell.pool_pinning.has_value());
  EXPECT_EQ(*cell.pool_pinning, sched_affinity_mask_policy::round_robin);
}

TEST(ru_sdr_dedicated_pool_config_test, defaults_are_valid)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(make_pool_yaml(""));

  const ru_sdr_unit_lower_phy_dedicated_pool_config& pool_cfg = cfg.expert_execution_cfg.threads.dedicated_pool;
  EXPECT_EQ(pool_cfg, ru_sdr_unit_lower_phy_dedicated_pool_config{});
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.tx);
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.rx);
  EXPECT_FALSE(pool_cfg.pool_mapped_executors.ul_alignment);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.dl_modulation);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.ul_demodulation);
  EXPECT_TRUE(pool_cfg.pool_mapped_executors.prach);
  EXPECT_FALSE(cfg.expert_execution_cfg.cell_affinities.front().pool_cpus.has_value());
  EXPECT_FALSE(cfg.expert_execution_cfg.cell_affinities.front().pool_pinning.has_value());
  EXPECT_TRUE(validate(cfg));
}

TEST(ru_sdr_dedicated_pool_config_test, rejects_no_mapped_executor)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                              "        pool_mapped_executors:\n"
                                                              "          dl_modulation: false\n"
                                                              "          ul_demodulation: false\n"
                                                              "          prach: false\n"));
  EXPECT_FALSE(validate(cfg));
}

TEST(ru_sdr_dedicated_pool_config_test, requires_a_thread_per_mapped_loop_plus_one)
{
  // Transmission and reception mapped to the pool require three threads.
  const std::string mapping = "        pool_mapped_executors:\n"
                              "          tx: true\n"
                              "          rx: true\n";
  EXPECT_FALSE(validate(parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                           "        nof_threads: 2\n" +
                                                           mapping))));
  EXPECT_TRUE(validate(parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                          "        nof_threads: 3\n" +
                                                          mapping))));
}

TEST(ru_sdr_dedicated_pool_config_test, rejects_more_threads_than_pool_cpus)
{
  const std::string pool = "      dedicated_pool:\n"
                           "        nof_threads: 4\n";
  // The pool uses the Radio Unit CPUs.
  EXPECT_FALSE(validate(parse_ru_sdr_config(make_pool_yaml(pool, "  cell_affinities:\n    - ru_cpus: 2-4\n"))));
  EXPECT_TRUE(validate(parse_ru_sdr_config(make_pool_yaml(pool, "  cell_affinities:\n    - ru_cpus: 2-5\n"))));
  // The pool uses its own CPUs.
  EXPECT_FALSE(validate(
      parse_ru_sdr_config(make_pool_yaml(pool, "  cell_affinities:\n    - ru_cpus: 2-9\n      pool_cpus: 6-8\n"))));
  EXPECT_TRUE(validate(
      parse_ru_sdr_config(make_pool_yaml(pool, "  cell_affinities:\n    - ru_cpus: 2-3\n      pool_cpus: 6-9\n"))));
}

TEST(ru_sdr_dedicated_pool_config_test, rejects_pool_settings_with_other_profiles)
{
  const std::string triple = base_yaml + "expert_execution:\n"
                                         "  threads:\n"
                                         "    lower_phy:\n"
                                         "      execution_profile: triple\n";
  EXPECT_TRUE(validate(parse_ru_sdr_config(triple)));
  EXPECT_FALSE(validate(parse_ru_sdr_config(triple + "      dedicated_pool:\n"
                                                     "        nof_threads: 4\n")));
  EXPECT_FALSE(validate(parse_ru_sdr_config(triple + "  cell_affinities:\n    - pool_cpus: 6-9\n")));
  EXPECT_FALSE(validate(parse_ru_sdr_config(triple + "  cell_affinities:\n    - pool_pinning: mask\n")));
}

TEST(ru_sdr_dedicated_pool_config_test, yaml_writer_round_trip)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                              "        nof_threads: 3\n"
                                                              "        backoff_period: 5\n"
                                                              "        priority: 95\n"
                                                              "        pool_mapped_executors:\n"
                                                              "          tx: true\n"
                                                              "          prach: false\n",
                                                              "  cell_affinities:\n"
                                                              "    - pool_cpus: 6-8\n"
                                                              "      pool_pinning: mask\n"));

  YAML::Node node;
  fill_ru_sdr_config_in_yaml_schema(node, cfg);
  std::stringstream yaml_text;
  yaml_text << node;

  ru_sdr_unit_config parsed = parse_ru_sdr_config(yaml_text.str());
  EXPECT_EQ(parsed.expert_execution_cfg.threads.execution_profile, lower_phy_thread_profile::dedicated_pool);
  EXPECT_EQ(parsed.expert_execution_cfg.threads.dedicated_pool, cfg.expert_execution_cfg.threads.dedicated_pool);
  ASSERT_EQ(parsed.expert_execution_cfg.cell_affinities.size(), 1);
  const ru_sdr_unit_cpu_affinities_cell_config& cell = parsed.expert_execution_cfg.cell_affinities.front();
  ASSERT_TRUE(cell.pool_cpus.has_value());
  EXPECT_EQ(cell.pool_cpus->get_cpu_ids(), cfg.expert_execution_cfg.cell_affinities.front().pool_cpus->get_cpu_ids());
  EXPECT_EQ(cell.pool_pinning, sched_affinity_mask_policy::mask);
}

TEST(ru_sdr_dedicated_pool_config_test, translates_to_worker_manager_config)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(make_pool_yaml("      dedicated_pool:\n"
                                                              "        nof_threads: 3\n"
                                                              "        backoff_period: 5\n"
                                                              "        priority: 95\n"
                                                              "        pool_mapped_executors:\n"
                                                              "          tx: true\n",
                                                              "  cell_affinities:\n"
                                                              "    - ru_cpus: 2-5\n"
                                                              "    - ru_cpus: 10-13\n"
                                                              "      pool_cpus: 14-16\n"));

  worker_manager_config wm_cfg;
  wm_cfg.config_affinities.resize(cfg.expert_execution_cfg.cell_affinities.size());
  fill_sdr_worker_manager_config(wm_cfg, cfg);

  ASSERT_TRUE(wm_cfg.ru_sdr_cfg.has_value());
  EXPECT_EQ(wm_cfg.ru_sdr_cfg->profile, worker_manager_config::ru_sdr_config::lower_phy_thread_profile::dedicated_pool);
  ASSERT_TRUE(wm_cfg.ru_sdr_cfg->dedicated_pool.has_value());
  const auto& pool_cfg = *wm_cfg.ru_sdr_cfg->dedicated_pool;
  EXPECT_EQ(pool_cfg.nof_threads, 3);
  EXPECT_EQ(pool_cfg.backoff_period, std::chrono::microseconds{5});
  EXPECT_EQ(pool_cfg.priority.native(), 95);
  EXPECT_TRUE(pool_cfg.pool_executors.tx);
  EXPECT_FALSE(pool_cfg.pool_executors.rx);
  EXPECT_TRUE(pool_cfg.pool_executors.dl_modulation);

  // The first cell shares the Radio Unit affinity. The second cell pool uses its own CPUs with the Radio Unit pinning.
  ASSERT_EQ(pool_cfg.cell_affinities.size(), 2);
  EXPECT_FALSE(pool_cfg.cell_affinities[0].has_value());
  ASSERT_TRUE(pool_cfg.cell_affinities[1].has_value());
  EXPECT_EQ(pool_cfg.cell_affinities[1]->type, sched_affinity_mask_types::ru);
  EXPECT_EQ(pool_cfg.cell_affinities[1]->mask.count(), 3);
  EXPECT_TRUE(pool_cfg.cell_affinities[1]->mask.test(14));
  EXPECT_EQ(pool_cfg.cell_affinities[1]->pinning_policy,
            cfg.expert_execution_cfg.cell_affinities[1].ru_cpu_cfg.pinning_policy);
}

TEST(ru_sdr_dedicated_pool_config_test, other_profiles_have_no_pool_in_worker_manager_config)
{
  ru_sdr_unit_config cfg = parse_ru_sdr_config(base_yaml + "expert_execution:\n"
                                                           "  threads:\n"
                                                           "    lower_phy:\n"
                                                           "      execution_profile: triple\n");

  worker_manager_config wm_cfg;
  wm_cfg.config_affinities.resize(cfg.expert_execution_cfg.cell_affinities.size());
  fill_sdr_worker_manager_config(wm_cfg, cfg);

  ASSERT_TRUE(wm_cfg.ru_sdr_cfg.has_value());
  EXPECT_EQ(wm_cfg.ru_sdr_cfg->profile, worker_manager_config::ru_sdr_config::lower_phy_thread_profile::triple);
  EXPECT_FALSE(wm_cfg.ru_sdr_cfg->dedicated_pool.has_value());
}

TEST(ru_sdr_dedicated_pool_config_test, pool_on_receive_worker_cpus_is_valid)
{
  // The pool shares pinned CPUs with the receive worker at a higher priority. The validator only warns.
  ru_sdr_unit_config cfg = parse_ru_sdr_config(
      make_pool_yaml("", "  cell_affinities:\n    - ru_cpus: 2-5\n      ru_pinning: mask\n      pool_cpus: 4-7\n"));
  EXPECT_TRUE(validate(cfg));
}
