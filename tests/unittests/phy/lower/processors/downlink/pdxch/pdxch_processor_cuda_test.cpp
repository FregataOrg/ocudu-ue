// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../../support/resource_grid_test_doubles.h"
#include "phy/lower/processors/downlink/pdxch/pdxch_baseband_modulator_accelerator.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_pool.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/antenna_ports.h"
#include "ocudu/phy/lower/modulation/modulation_factories.h"
#include "ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_baseband.h"
#include "ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_factories.h"
#include "ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_notifier.h"
#include "ocudu/phy/lower/processors/downlink/pdxch/pdxch_processor_request_handler.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/ran/resource_block.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

/// Baseband gain back-off in decibels.
constexpr float gain_backoff_dB = 12.0F;
/// Shape of the cell the slots are modulated for.
constexpr subcarrier_spacing scs             = subcarrier_spacing::kHz30;
constexpr cyclic_prefix      cp              = cyclic_prefix::NORMAL;
constexpr unsigned           bandwidth_rb    = 51;
constexpr double             center_freq_Hz  = 3.5e9;
constexpr antenna_topology   tx_ant_topology = antenna_topology::two_port;
/// Number of slots the case modulates.
constexpr unsigned nof_slots_test = 4;
/// Largest difference the two modulations are allowed, in units of the least significant bit.
constexpr float sample_tolerance = 2.0F;

/// Counts the slots the processor reports as late.
class pdxch_processor_notifier_counter : public pdxch_processor_notifier
{
public:
  void on_pdxch_request_late(const resource_grid_context& /* context */) override { ++nof_late; }

  unsigned nof_late = 0;
};

/// Holds the processor and everything it needs, so that the case drives the two processors alike.
struct processor_under_test {
  std::unique_ptr<pdxch_processor> processor;
  manual_task_worker               executor{MAX_NSYMB_PER_SLOT * MAX_PORTS};
  pdxch_processor_notifier_counter notifier;
};

/// Builds a processor from the given factory, or leaves it empty when the factory is not available.
std::unique_ptr<processor_under_test> make_processor(const std::shared_ptr<pdxch_processor_factory>& factory)
{
  if (factory == nullptr) {
    return nullptr;
  }

  auto under_test = std::make_unique<processor_under_test>();

  pdxch_processor_configuration config = {.cp              = cp,
                                          .scs             = scs,
                                          .srate           = sampling_rate::from_MHz(61.44),
                                          .bandwidth_rb    = bandwidth_rb,
                                          .center_freq_Hz  = center_freq_Hz,
                                          .tx_ant_topology = tx_ant_topology};

  under_test->processor = factory->create(config, under_test->executor);
  if (under_test->processor == nullptr) {
    return nullptr;
  }

  under_test->processor->connect(under_test->notifier);

  return under_test;
}

/// Fills every resource element of every port and OFDM symbol with a pseudo-random value.
void fill_grid(resource_grid& grid, std::mt19937& rgen)
{
  std::uniform_real_distribution<float> dist(-1.0F, 1.0F);

  unsigned nof_ports      = get_total_nof_beams(tx_ant_topology);
  unsigned nof_subcarrier = bandwidth_rb * NOF_SUBCARRIERS_PER_RB;

  std::vector<cf_t> symbol(nof_subcarrier);
  for (unsigned i_port = 0; i_port != nof_ports; ++i_port) {
    for (unsigned i_symbol = 0; i_symbol != MAX_NSYMB_PER_SLOT; ++i_symbol) {
      std::generate(symbol.begin(), symbol.end(), [&dist, &rgen]() { return cf_t(dist(rgen), dist(rgen)); });
      grid.get_writer().put(i_port, i_symbol, 0, symbol);
    }
  }
}

/// Modulates one slot and returns the baseband buffer the processor produced.
baseband_gateway_buffer_ptr
modulate_slot(processor_under_test& under_test, const shared_resource_grid& grid, slot_point slot)
{
  under_test.processor->get_request_handler().handle_request(grid, resource_grid_context{.slot = slot, .sector = 0});

  // The modulation tasks are deferred, so they run here.
  while (under_test.executor.has_pending_tasks()) {
    under_test.executor.try_run_next();
  }

  return under_test.processor->get_baseband().process_slot(
      pdxch_processor_baseband::slot_context{.slot = slot, .sector = 0});
}

} // namespace

TEST(pdxch_processor_cuda_test, modulates_a_slot_as_the_cpu_does)
{
  ocudulog::init();

  ofdm_factory_generic_configuration ofdm_config = {.dft_factory = create_dft_processor_factory_fftw_fast()};
  ASSERT_NE(ofdm_config.dft_factory, nullptr) << "No DFT factory is available";
  std::shared_ptr<ofdm_modulator_factory> ofdm_factory = create_ofdm_modulator_factory_generic(ofdm_config);
  ASSERT_NE(ofdm_factory, nullptr);

  std::unique_ptr<processor_under_test> gpu =
      make_processor(create_pdxch_processor_factory_cuda(ofdm_factory, gain_backoff_dB));
  ASSERT_NE(gpu, nullptr) << "No CUDA device is available for the PDxCH processor";

  std::unique_ptr<processor_under_test> cpu =
      make_processor(create_pdxch_processor_factory_sw(ofdm_factory, gain_backoff_dB));
  ASSERT_NE(cpu, nullptr);

  std::shared_ptr<resource_grid_factory> rg_factory = create_resource_grid_factory();
  ASSERT_NE(rg_factory, nullptr);
  std::unique_ptr<resource_grid> grid = rg_factory->create(
      get_total_nof_beams(tx_ant_topology), MAX_NSYMB_PER_SLOT, bandwidth_rb * NOF_SUBCARRIERS_PER_RB);
  ASSERT_NE(grid, nullptr);

  std::mt19937             rgen(0);
  shared_resource_grid_spy shared_grid(*grid);

  for (unsigned i_slot = 0; i_slot != nof_slots_test; ++i_slot) {
    slot_point slot(to_numerology_value(scs), i_slot);
    fill_grid(*grid, rgen);

    baseband_gateway_buffer_ptr cpu_samples = modulate_slot(*cpu, shared_grid.get_grid(), slot);
    ASSERT_TRUE(cpu_samples) << "The CPU processor produced no samples for slot " << i_slot;
    baseband_gateway_buffer_ptr gpu_samples = modulate_slot(*gpu, shared_grid.get_grid(), slot);
    ASSERT_TRUE(gpu_samples) << "The accelerated processor produced no samples for slot " << i_slot;

    ASSERT_EQ(gpu_samples->get_nof_channels(), cpu_samples->get_nof_channels());
    ASSERT_EQ(gpu_samples->get_nof_samples(), cpu_samples->get_nof_samples());

    for (unsigned i_port = 0, nof_ports = cpu_samples->get_nof_channels(); i_port != nof_ports; ++i_port) {
      span<const ci16_t> expected = cpu_samples->get_reader().get_channel_buffer(i_port);
      span<const ci16_t> produced = gpu_samples->get_reader().get_channel_buffer(i_port);

      for (unsigned i_sample = 0, nof_samples = expected.size(); i_sample != nof_samples; ++i_sample) {
        ASSERT_NEAR(static_cast<float>(produced[i_sample].real()),
                    static_cast<float>(expected[i_sample].real()),
                    sample_tolerance)
            << "slot " << i_slot << " port " << i_port << " sample " << i_sample;
        ASSERT_NEAR(static_cast<float>(produced[i_sample].imag()),
                    static_cast<float>(expected[i_sample].imag()),
                    sample_tolerance)
            << "slot " << i_slot << " port " << i_port << " sample " << i_sample;
      }
    }
  }

  ASSERT_EQ(gpu->notifier.nof_late, 0);
  ASSERT_EQ(cpu->notifier.nof_late, 0);

  gpu->processor->stop();
  cpu->processor->stop();
}

TEST(pdxch_processor_cuda_test, the_accelerator_takes_both_slots_of_a_subframe)
{
  ocudulog::init();

  sampling_rate srate                = sampling_rate::from_MHz(61.44);
  unsigned      nof_ports            = get_total_nof_beams(tx_ant_topology);
  unsigned      nof_symbols_per_slot = get_nsymb_per_slot(cp);
  unsigned      dft_size             = srate.get_dft_size(scs);
  unsigned      nof_slots_sf         = get_nof_slots_per_subframe(scs);

  // The processor builds the accelerator with these parameters.
  pdxch_baseband_modulator_accelerator_config config = {.scs            = scs,
                                                        .cp             = cp,
                                                        .srate          = srate,
                                                        .nof_ports      = nof_ports,
                                                        .scale          = convert_dB_to_amplitude(-gain_backoff_dB),
                                                        .center_freq_Hz = center_freq_Hz,
                                                        .wait_timeout   = std::chrono::milliseconds(1)};

  std::unique_ptr<pdxch_baseband_modulator_accelerator> accelerator =
      create_cuda_pdxch_baseband_modulator_accelerator(config);
  ASSERT_NE(accelerator, nullptr) << "No CUDA device is available for the PDxCH accelerator";

  std::shared_ptr<resource_grid_factory> rg_factory = create_resource_grid_factory();
  ASSERT_NE(rg_factory, nullptr);
  std::unique_ptr<resource_grid> grid =
      rg_factory->create(nof_ports, MAX_NSYMB_PER_SLOT, bandwidth_rb * NOF_SUBCARRIERS_PER_RB);
  ASSERT_NE(grid, nullptr);

  std::mt19937 rgen(0);
  fill_grid(*grid, rgen);

  baseband_gateway_buffer_pool buffer_pool(1, nof_ports, srate.to_kHz());

  // The baseband buffer of a slot comes from a pool, as it does in the lower PHY.
  for (unsigned i_slot = 0; i_slot != nof_slots_sf; ++i_slot) {
    unsigned              i_symbol_sf_begin = i_slot * nof_symbols_per_slot;
    std::vector<unsigned> symbol_sizes(nof_symbols_per_slot);
    unsigned              nof_samples_slot = 0;
    for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
      symbol_sizes[i_symbol] = cp.get_length(i_symbol_sf_begin + i_symbol, scs).to_samples(srate.to_Hz()) + dft_size;
      nof_samples_slot += symbol_sizes[i_symbol];
    }

    baseband_gateway_buffer_ptr buffer = buffer_pool.get();
    ASSERT_TRUE(buffer);
    buffer->resize(nof_samples_slot);

    ASSERT_TRUE(accelerator->modulate(
        buffer->get_writer(), grid->get_reader(), i_symbol_sf_begin, span<const unsigned>(symbol_sizes)))
        << "The accelerator refused slot " << i_slot;
  }
}
