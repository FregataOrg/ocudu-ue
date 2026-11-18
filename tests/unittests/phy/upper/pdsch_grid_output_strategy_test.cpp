// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit tests of the PDSCH grid output strategy.

#include "../support/resource_grid_test_doubles.h"
#include "pdsch_grid_output_strategy.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/support/support_factories.h"
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

/// Dimensions of the grid the tests write.
constexpr unsigned nof_ports   = 1;
constexpr unsigned nof_symbols = 14;
constexpr unsigned nof_subc    = 24;

resource_grid_context make_context()
{
  return {.slot = slot_point(0, 0), .sector = 0};
}

ocudulog::basic_logger& test_logger()
{
  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("TEST", false);
  logger.set_level(ocudulog::basic_levels::none);
  return logger;
}

} // namespace

TEST(pdsch_grid_output_strategy_test, pdsch_writes_the_grid_of_the_slot_without_a_device_writer)
{
  std::unique_ptr<resource_grid> grid = create_resource_grid_factory()->create(nof_ports, nof_symbols, nof_subc);
  ASSERT_NE(grid, nullptr);

  shared_resource_grid_spy spy(*grid);
  shared_resource_grid     shared_grid = spy.get_grid();
  resource_grid_writer*    host_writer = &shared_grid.get_writer();

  pdsch_grid_output_config config;
  config.use_device_grid_writer = false;

  std::unique_ptr<pdsch_grid_output_strategy> strategy = create_pdsch_grid_output_strategy(test_logger(), config);
  ASSERT_NE(strategy, nullptr);

  strategy->configure(make_context(), shared_grid);
  EXPECT_EQ(&strategy->get_pdsch_writer(shared_grid), host_writer);
  // A strategy that leaves PDSCH on the host always hands the slot on.
  EXPECT_TRUE(strategy->before_send_grid());
}

TEST(pdsch_grid_output_strategy_test, a_writer_working_on_the_host_offers_no_device_mapping)
{
  std::unique_ptr<resource_grid> grid = create_resource_grid_factory()->create(nof_ports, nof_symbols, nof_subc);
  ASSERT_NE(grid, nullptr);

  shared_resource_grid_spy spy(*grid);
  shared_resource_grid     shared_grid = spy.get_grid();

  EXPECT_EQ(shared_grid.get_writer().get_device_grid_mapping(), nullptr);
}
