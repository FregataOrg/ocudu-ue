// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../../support/resource_grid_test_doubles.h"
#include "phy/lower/processors/uplink/puxch/puxch_baseband_demodulator_accelerator.h"
#include "puxch_processor_notifier_test_doubles.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_pool.h"
#include "ocudu/gateways/baseband/buffer/baseband_gateway_buffer_ptr_view.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/lower/lower_phy_rx_symbol_context.h"
#include "ocudu/phy/lower/modulation/modulation_factories.h"
#include "ocudu/phy/lower/processors/uplink/puxch/puxch_processor_baseband.h"
#include "ocudu/phy/lower/processors/uplink/puxch/puxch_processor_factories.h"
#include "ocudu/phy/lower/processors/uplink/puxch/puxch_processor_request_handler.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/ran/resource_block.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

/// Shape of the cell the OFDM symbols are demodulated for.
constexpr subcarrier_spacing scs               = subcarrier_spacing::kHz30;
constexpr cyclic_prefix      cp                = cyclic_prefix::NORMAL;
constexpr unsigned           bandwidth_rb      = 51;
constexpr double             center_freq_Hz    = 3.5e9;
constexpr unsigned           nof_rx_ports      = 2;
constexpr unsigned           sector_id         = 0;
constexpr float              dft_window_offset = 0.5F;
/// Number of slots the case demodulates, which covers the 2 slots of a subframe.
constexpr unsigned nof_slots_test = 4;
/// Largest difference the two demodulations are allowed on a resource element.
constexpr float subcarrier_tolerance = 0.02F;

/// Holds the processor and everything it needs, so that the case drives the two processors alike.
struct processor_under_test {
  std::unique_ptr<puxch_processor> processor;
  manual_task_worker               executor{MAX_NSYMB_PER_SLOT * nof_rx_ports};
  puxch_processor_notifier_spy     notifier;
  std::unique_ptr<resource_grid>   grid;
};

/// Builds a processor from the given factory, or leaves it empty when the factory is not available.
std::unique_ptr<processor_under_test> make_processor(const std::shared_ptr<puxch_processor_factory>& factory,
                                                     const std::shared_ptr<resource_grid_factory>&   rg_factory)
{
  if (factory == nullptr) {
    return nullptr;
  }

  auto under_test = std::make_unique<processor_under_test>();

  puxch_processor_configuration config = {.cp                = cp,
                                          .scs               = scs,
                                          .srate             = sampling_rate::from_MHz(61.44),
                                          .bandwidth_rb      = bandwidth_rb,
                                          .dft_window_offset = dft_window_offset,
                                          .center_freq_Hz    = center_freq_Hz,
                                          .nof_rx_ports      = nof_rx_ports};

  under_test->processor = factory->create(config, under_test->executor);
  if (under_test->processor == nullptr) {
    return nullptr;
  }

  under_test->processor->connect(under_test->notifier);
  under_test->grid = rg_factory->create(nof_rx_ports, MAX_NSYMB_PER_SLOT, bandwidth_rb * NOF_SUBCARRIERS_PER_RB);

  return under_test;
}

/// Demodulates one slot of baseband samples, one OFDM symbol after another.
void demodulate_slot(processor_under_test&                   under_test,
                     const shared_resource_grid&             grid,
                     slot_point                              slot,
                     baseband_gateway_buffer_pool&           buffer_pool,
                     const std::vector<std::vector<ci16_t>>& samples,
                     sampling_rate                           srate)
{
  under_test.processor->get_request_handler().handle_request(grid.copy(), {.slot = slot, .sector = sector_id});

  unsigned nof_symbols_per_slot = get_nsymb_per_slot(cp);
  for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
    unsigned i_symbol_sf = i_symbol + slot.subframe_slot_index() * nof_symbols_per_slot;
    unsigned symbol_size = samples[i_symbol * nof_rx_ports].size();

    baseband_gateway_buffer_ptr buffer = buffer_pool.get();
    ASSERT_TRUE(buffer) << "The pool holds no buffer for symbol " << i_symbol;
    buffer->resize(symbol_size);
    for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
      span<const ci16_t> source = samples[i_symbol * nof_rx_ports + i_port];
      std::copy(source.begin(), source.end(), (*buffer)[i_port].begin());
    }

    lower_phy_rx_symbol_context context = {
        .slot = slot, .sector = sector_id, .nof_symbols = i_symbol, .is_valid = true};
    ASSERT_TRUE(under_test.processor->get_baseband().process_symbol(
        baseband_gateway_buffer_ptr_view(std::move(buffer), 0, symbol_size), context))
        << "The processor refused symbol " << i_symbol_sf;

    // The demodulation tasks are deferred, so they run here.
    while (under_test.executor.has_pending_tasks()) {
      under_test.executor.try_run_next();
    }
  }
}

} // namespace

TEST(puxch_processor_cuda_test, demodulates_a_slot_as_the_cpu_does)
{
  ocudulog::init();

  sampling_rate srate                = sampling_rate::from_MHz(61.44);
  unsigned      nof_symbols_per_slot = get_nsymb_per_slot(cp);
  unsigned      nof_subcarriers      = bandwidth_rb * NOF_SUBCARRIERS_PER_RB;
  unsigned      base_symbol_size     = srate.get_dft_size(scs);

  ofdm_factory_generic_configuration ofdm_config = {.dft_factory = create_dft_processor_factory_fftw_fast()};
  ASSERT_NE(ofdm_config.dft_factory, nullptr) << "No DFT factory is available";
  std::shared_ptr<ofdm_demodulator_factory> ofdm_factory = create_ofdm_demodulator_factory_generic(ofdm_config);
  ASSERT_NE(ofdm_factory, nullptr);

  std::shared_ptr<resource_grid_factory> rg_factory = create_resource_grid_factory();
  ASSERT_NE(rg_factory, nullptr);

  std::unique_ptr<processor_under_test> gpu =
      make_processor(create_puxch_processor_factory_cuda(ofdm_factory), rg_factory);
  ASSERT_NE(gpu, nullptr) << "No CUDA device is available for the PUxCH processor";

  std::unique_ptr<processor_under_test> cpu =
      make_processor(create_puxch_processor_factory_sw(ofdm_factory), rg_factory);
  ASSERT_NE(cpu, nullptr);

  shared_resource_grid_spy gpu_grid(*gpu->grid);
  shared_resource_grid_spy cpu_grid(*cpu->grid);

  baseband_gateway_buffer_pool buffer_pool(2 * nof_symbols_per_slot, nof_rx_ports, 2 * base_symbol_size);

  std::mt19937                           rgen(0);
  std::uniform_int_distribution<int16_t> dist(-10000, 10000);

  for (unsigned i_slot = 0; i_slot != nof_slots_test; ++i_slot) {
    slot_point slot(to_numerology_value(scs), i_slot);

    // Build the samples of every OFDM symbol and antenna port of the slot.
    std::vector<std::vector<ci16_t>> samples;
    for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
      unsigned i_symbol_sf = i_symbol + slot.subframe_slot_index() * nof_symbols_per_slot;
      unsigned symbol_size = cp.get_length(i_symbol_sf, scs).to_samples(srate.to_Hz()) + base_symbol_size;
      for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
        std::vector<ci16_t>& symbol = samples.emplace_back(symbol_size);
        std::generate(symbol.begin(), symbol.end(), [&dist, &rgen]() { return ci16_t(dist(rgen), dist(rgen)); });
      }
    }

    demodulate_slot(*cpu, cpu_grid.get_grid(), slot, buffer_pool, samples, srate);
    demodulate_slot(*gpu, gpu_grid.get_grid(), slot, buffer_pool, samples, srate);

    for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
      for (unsigned i_symbol = 0; i_symbol != nof_symbols_per_slot; ++i_symbol) {
        span<const cbf16_t> expected = cpu->grid->get_reader().get_view(i_port, i_symbol);
        span<const cbf16_t> produced = gpu->grid->get_reader().get_view(i_port, i_symbol);
        ASSERT_EQ(produced.size(), nof_subcarriers);

        for (unsigned i_subc = 0; i_subc != nof_subcarriers; ++i_subc) {
          cf_t reference = to_cf(expected[i_subc]);
          cf_t value     = to_cf(produced[i_subc]);
          ASSERT_NEAR(value.real(), reference.real(), subcarrier_tolerance)
              << "slot " << i_slot << " port " << i_port << " symbol " << i_symbol << " subcarrier " << i_subc;
          ASSERT_NEAR(value.imag(), reference.imag(), subcarrier_tolerance)
              << "slot " << i_slot << " port " << i_port << " symbol " << i_symbol << " subcarrier " << i_subc;
        }
      }
    }
  }

  // Every OFDM symbol of every slot is notified, and none of them is invalid.
  ASSERT_TRUE(gpu->notifier.get_request_late().empty());
  ASSERT_TRUE(gpu->notifier.get_request_discarded().empty());
  ASSERT_EQ(gpu->notifier.get_rx_symbol().size(), nof_slots_test * nof_symbols_per_slot);
  for (const auto& rx_symbol : gpu->notifier.get_rx_symbol()) {
    ASSERT_TRUE(rx_symbol.context.is_valid);
  }

  gpu->processor->stop();
  cpu->processor->stop();
}

TEST(puxch_processor_cuda_test, the_accelerator_takes_every_symbol_of_a_subframe)
{
  ocudulog::init();

  sampling_rate srate                = sampling_rate::from_MHz(61.44);
  unsigned      nof_symbols_per_slot = get_nsymb_per_slot(cp);
  unsigned      base_symbol_size     = srate.get_dft_size(scs);
  unsigned      nof_symbols_sf       = nof_symbols_per_slot * get_nof_slots_per_subframe(scs);

  // The processor builds the accelerator with these parameters.
  puxch_baseband_demodulator_accelerator_config config = {
      .scs                       = scs,
      .cp                        = cp,
      .srate                     = srate,
      .nof_ports                 = nof_rx_ports,
      .nof_samples_window_offset = static_cast<unsigned>(
          static_cast<float>(cp.get_length(1, scs).to_samples(srate.to_Hz())) * dft_window_offset),
      .scale          = 1.0F / std::sqrt(static_cast<float>(bandwidth_rb * NOF_SUBCARRIERS_PER_RB)),
      .center_freq_Hz = center_freq_Hz,
      .wait_timeout   = std::chrono::milliseconds(1)};

  std::unique_ptr<puxch_baseband_demodulator_accelerator> accelerator =
      create_cuda_puxch_baseband_demodulator_accelerator(config);
  ASSERT_NE(accelerator, nullptr) << "No CUDA device is available for the PUxCH accelerator";

  std::shared_ptr<resource_grid_factory> rg_factory = create_resource_grid_factory();
  ASSERT_NE(rg_factory, nullptr);
  std::unique_ptr<resource_grid> grid =
      rg_factory->create(nof_rx_ports, MAX_NSYMB_PER_SLOT, bandwidth_rb * NOF_SUBCARRIERS_PER_RB);
  ASSERT_NE(grid, nullptr);

  baseband_gateway_buffer_pool buffer_pool(1, nof_rx_ports, 2 * base_symbol_size);

  std::mt19937                           rgen(0);
  std::uniform_int_distribution<int16_t> dist(-10000, 10000);

  // The baseband buffer of a slot comes from a pool, as it does in the lower PHY.
  for (unsigned i_symbol_sf = 0; i_symbol_sf != nof_symbols_sf; ++i_symbol_sf) {
    unsigned symbol_size = cp.get_length(i_symbol_sf, scs).to_samples(srate.to_Hz()) + base_symbol_size;

    baseband_gateway_buffer_ptr buffer = buffer_pool.get();
    ASSERT_TRUE(buffer);
    buffer->resize(symbol_size);
    for (unsigned i_port = 0; i_port != nof_rx_ports; ++i_port) {
      span<ci16_t> port_samples = (*buffer)[i_port];
      std::generate(
          port_samples.begin(), port_samples.end(), [&dist, &rgen]() { return ci16_t(dist(rgen), dist(rgen)); });
    }

    baseband_gateway_buffer_ptr_view samples(std::move(buffer), 0, symbol_size);
    ASSERT_TRUE(accelerator->demodulate(grid->get_writer(), samples, i_symbol_sf))
        << "The accelerator refused symbol " << i_symbol_sf;
  }
}
