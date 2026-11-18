// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit tests of the PDSCH grid output strategy that keeps the grid on the device.

#include "../support/resource_grid_test_doubles.h"
#include "pdsch_grid_output_strategy.h"
#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/phy/support/device_grid_mapping.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/support/support_factories.h"
#include <cuda_runtime.h>
#include <gtest/gtest.h>

using namespace ocudu;

namespace {

/// Dimensions of the grid the tests write.
constexpr unsigned nof_ports   = 1;
constexpr unsigned nof_symbols = 14;
constexpr unsigned nof_subc    = 24;

/// Position of the resource element the kernel stands in for writing.
constexpr unsigned written_symbol = 3;
constexpr unsigned written_subc   = 7;

bool has_cuda_device()
{
  int nof_devices = 0;
  return (::cudaGetDeviceCount(&nof_devices) == cudaSuccess) && (nof_devices > 0);
}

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

class pdsch_grid_output_strategy_cuda_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    if (!has_cuda_device()) {
      GTEST_SKIP() << "No CUDA device available";
    }
    cuda::cuda_expected<cuda::cuda_stream> created_stream = cuda::cuda_stream::create();
    ASSERT_TRUE(created_stream.has_value());
    stream = std::move(created_stream.value());

    grid = create_resource_grid_factory()->create(nof_ports, nof_symbols, nof_subc);
    ASSERT_NE(grid, nullptr);
  }

  cuda::cuda_stream              stream;
  std::unique_ptr<resource_grid> grid;
};

} // namespace

TEST_F(pdsch_grid_output_strategy_cuda_test, pdsch_writes_a_device_grid_when_the_device_writer_is_asked_for)
{
  shared_resource_grid_spy spy(*grid);
  shared_resource_grid     shared_grid = spy.get_grid();
  resource_grid_writer*    host_writer = &shared_grid.get_writer();

  pdsch_grid_output_config config;
  config.use_device_grid_writer = true;

  std::unique_ptr<pdsch_grid_output_strategy> strategy = create_pdsch_grid_output_strategy(test_logger(), config);
  ASSERT_NE(strategy, nullptr);

  strategy->configure(make_context(), shared_grid);

  resource_grid_writer& pdsch_writer = strategy->get_pdsch_writer(shared_grid);
  EXPECT_NE(&pdsch_writer, host_writer);
  EXPECT_NE(pdsch_writer.get_device_grid_mapping(), nullptr);

  EXPECT_TRUE(strategy->before_send_grid());
}

TEST_F(pdsch_grid_output_strategy_cuda_test, what_the_device_grid_holds_reaches_the_grid_of_the_slot)
{
  shared_resource_grid_spy spy(*grid);
  shared_resource_grid     shared_grid = spy.get_grid();

  pdsch_grid_output_config config;
  config.use_device_grid_writer = true;

  std::unique_ptr<pdsch_grid_output_strategy> strategy = create_pdsch_grid_output_strategy(test_logger(), config);
  ASSERT_NE(strategy, nullptr);
  strategy->configure(make_context(), shared_grid);

  resource_grid_writer&      pdsch_writer = strategy->get_pdsch_writer(shared_grid);
  cuda::device_grid_mapping* mapping      = pdsch_writer.get_device_grid_mapping();
  ASSERT_NE(mapping, nullptr);

  // The grid of the slot carries a value where the kernel writes nothing, so a merge that cleared
  // the resource elements it did not write would be caught below.
  const bf16_t  host_real           = to_bf16(0.75F);
  const bf16_t  host_imag           = to_bf16(-0.125F);
  span<cbf16_t> untouched_view      = pdsch_writer.get_view(0, written_symbol + 1);
  untouched_view[written_subc].real = host_real;
  untouched_view[written_subc].imag = host_imag;

  ASSERT_TRUE(mapping->prepare(stream).has_value());

  // A kernel writes the device grid here. The copy stands in for one, queued on the same stream so
  // that it runs after the grid has been cleared.
  const bf16_t          real = to_bf16(0.5F);
  const bf16_t          imag = to_bf16(-0.25F);
  std::vector<uint16_t> words(static_cast<size_t>(nof_ports) * nof_symbols * nof_subc * 2U, 0);
  const unsigned        word_index = (written_symbol * nof_subc + written_subc) * 2U;
  words[word_index]                = real.value();
  words[word_index + 1]            = imag.value();

  span<uint16_t> device_grid = mapping->get_grid();
  ASSERT_EQ(device_grid.size(), words.size());
  ASSERT_EQ(::cudaMemcpyAsync(device_grid.data(),
                              words.data(),
                              words.size() * sizeof(uint16_t),
                              cudaMemcpyHostToDevice,
                              static_cast<cudaStream_t>(stream.native())),
            cudaSuccess);

  ASSERT_TRUE(mapping->enqueued(stream).has_value());

  EXPECT_TRUE(strategy->before_send_grid());

  span<const cbf16_t> written = grid->get_reader().get_view(0, written_symbol);
  EXPECT_EQ(written[written_subc].real, real);
  EXPECT_EQ(written[written_subc].imag, imag);

  // A resource element the kernel left at zero keeps what the grid of the slot held.
  span<const cbf16_t> untouched = grid->get_reader().get_view(0, written_symbol + 1);
  EXPECT_EQ(untouched[written_subc].real, host_real);
  EXPECT_EQ(untouched[written_subc].imag, host_imag);
}
