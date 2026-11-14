// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/adt/span.h"
#include "ocudu/ru/sdr/ru_sdr_executor_mapper.h"
#include "ocudu/support/executors/task_executor.h"
#include <array>
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

/// Task executor that runs the tasks inline and counts them.
class counting_executor : public task_executor
{
public:
  bool execute(unique_task task) override
  {
    ++nof_tasks;
    task();
    return true;
  }

  bool defer(unique_task task) override { return execute(std::move(task)); }

  unsigned nof_tasks = 0;
};

/// Executors of a cell, in the order of ru_sdr_executor_mapper_dedicated_pool_configuration::cell_executors.
struct cell_test_executors {
  counting_executor dl;
  counting_executor ul;
  counting_executor ul_demod;
  counting_executor prach;
  counting_executor tx;
  counting_executor rx;
};

ru_sdr_executor_mapper_dedicated_pool_configuration make_config(counting_executor&        radio,
                                                                span<cell_test_executors> cells)
{
  ru_sdr_executor_mapper_dedicated_pool_configuration config;
  config.radio_exec = &radio;
  for (auto& cell : cells) {
    config.baseband_exec.push_back({.dl_exec       = &cell.dl,
                                    .ul_exec       = &cell.ul,
                                    .ul_demod_exec = &cell.ul_demod,
                                    .prach_exec    = &cell.prach,
                                    .tx_exec       = &cell.tx,
                                    .rx_exec       = &cell.rx});
  }
  return config;
}

/// Returns the executors of a sector mapper, in the same order as cell_test_executors.
std::array<task_executor*, 6> get_sector_executors(ru_sdr_sector_executor_mapper& sector)
{
  return {&sector.downlink_executor(),
          &sector.uplink_executor(),
          &sector.uplink_demodulation_executor(),
          &sector.prach_executor(),
          &sector.transmitter_executor(),
          &sector.receiver_executor()};
}

std::array<counting_executor*, 6> get_cell_executors(cell_test_executors& cell)
{
  return {&cell.dl, &cell.ul, &cell.ul_demod, &cell.prach, &cell.tx, &cell.rx};
}

} // namespace

TEST(ru_sdr_executor_mapper_dedicated_pool, maps_every_executor_of_every_cell)
{
  counting_executor                  radio;
  std::array<cell_test_executors, 2> cells;

  std::unique_ptr<ru_sdr_executor_mapper> mapper = create_ru_sdr_executor_mapper(make_config(radio, cells));
  ASSERT_NE(mapper, nullptr);

  EXPECT_EQ(&mapper->asynchronous_radio_executor(), &radio);
  for (unsigned i_cell = 0; i_cell != cells.size(); ++i_cell) {
    std::array<task_executor*, 6>     mapped   = get_sector_executors((*mapper)[i_cell]);
    std::array<counting_executor*, 6> expected = get_cell_executors(cells[i_cell]);
    for (unsigned i_exec = 0; i_exec != mapped.size(); ++i_exec) {
      EXPECT_EQ(mapped[i_exec], expected[i_exec]) << "cell=" << i_cell << " executor=" << i_exec;
    }
  }
}

TEST(ru_sdr_executor_mapper_dedicated_pool, executors_can_share_a_task_executor)
{
  counting_executor                  radio;
  counting_executor                  pool;
  std::array<cell_test_executors, 1> cells;

  ru_sdr_executor_mapper_dedicated_pool_configuration config = make_config(radio, cells);
  config.baseband_exec[0].dl_exec                            = &pool;
  config.baseband_exec[0].ul_demod_exec                      = &pool;
  config.baseband_exec[0].prach_exec                         = &pool;

  std::unique_ptr<ru_sdr_executor_mapper> mapper = create_ru_sdr_executor_mapper(config);
  ASSERT_NE(mapper, nullptr);

  ru_sdr_sector_executor_mapper& sector = (*mapper)[0];
  EXPECT_EQ(&sector.downlink_executor(), &pool);
  EXPECT_EQ(&sector.uplink_demodulation_executor(), &pool);
  EXPECT_EQ(&sector.prach_executor(), &pool);
  EXPECT_EQ(&sector.uplink_executor(), &cells[0].ul);
  EXPECT_EQ(&sector.transmitter_executor(), &cells[0].tx);
  EXPECT_EQ(&sector.receiver_executor(), &cells[0].rx);
}

TEST(ru_sdr_executor_mapper_dedicated_pool, decorated_executors_forward_to_the_given_executors)
{
  counting_executor                  radio;
  std::array<cell_test_executors, 2> cells;

  ru_sdr_executor_mapper_dedicated_pool_configuration config = make_config(radio, cells);
  config.executor_tracing_enable                             = true;

  std::unique_ptr<ru_sdr_executor_mapper> mapper = create_ru_sdr_executor_mapper(config);
  ASSERT_NE(mapper, nullptr);

  for (unsigned i_cell = 0; i_cell != cells.size(); ++i_cell) {
    std::array<task_executor*, 6>     mapped   = get_sector_executors((*mapper)[i_cell]);
    std::array<counting_executor*, 6> expected = get_cell_executors(cells[i_cell]);
    for (unsigned i_exec = 0; i_exec != mapped.size(); ++i_exec) {
      // The tracing decorator wraps the given executor.
      EXPECT_NE(mapped[i_exec], expected[i_exec]);

      bool task_run = false;
      EXPECT_TRUE(mapped[i_exec]->execute([&task_run]() { task_run = true; }));
      EXPECT_TRUE(task_run);
      EXPECT_EQ(expected[i_exec]->nof_tasks, 1) << "cell=" << i_cell << " executor=" << i_exec;
    }
  }
}
