// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "phy/lower/modulation/ofdm_prach_demodulator_cuda.h"
#include "phy/lower/modulation/prach_occasion_geometry.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/phy/lower/modulation/modulation_factories.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

/// Shape of the cell the PRACH occasions are demodulated for.
constexpr unsigned        nof_prb_ul_grid = 51;
constexpr unsigned        rb_offset       = 3;
constexpr unsigned        start_symbol    = 0;
constexpr unsigned        port            = 0;
constexpr frequency_range fr              = frequency_range::FR1;
/// Largest difference the two demodulations are allowed on a subcarrier.
constexpr float subcarrier_tolerance = 0.02F;

/// Counts the occasions the accelerated demodulator hands back to the CPU.
class prach_demodulator_fallback_spy : public ofdm_prach_demodulator
{
public:
  explicit prach_demodulator_fallback_spy(std::unique_ptr<ofdm_prach_demodulator> inner_) : inner(std::move(inner_)) {}

  void demodulate(prach_buffer& buffer, span<const ci16_t> input, const configuration& config) override
  {
    ++nof_demodulations;
    inner->demodulate(buffer, input, config);
  }

  unsigned get_nof_demodulations() const { return nof_demodulations; }

private:
  std::unique_ptr<ofdm_prach_demodulator> inner;
  unsigned                                nof_demodulations = 0;
};

/// Builds a PRACH buffer that holds every occasion of the given format.
std::unique_ptr<prach_buffer>
make_buffer(prach_format_type format, unsigned nof_td_occasions, unsigned nof_fd_occasions)
{
  if (is_long_preamble(format)) {
    return create_prach_buffer_long(1, nof_fd_occasions);
  }

  return create_prach_buffer_short(1, nof_td_occasions, nof_fd_occasions);
}

/// Parameters of one case: PRACH format, uplink subcarrier spacing and number of time domain occasions.
using PrachDemodulatorCudaParams = std::tuple<prach_format_type, subcarrier_spacing, unsigned>;

class PrachDemodulatorCudaFixture : public ::testing::TestWithParam<PrachDemodulatorCudaParams>
{
protected:
  static constexpr unsigned nof_fd_occasions = 2;

  void SetUp() override
  {
    ocudulog::init();

    format           = std::get<0>(GetParam());
    pusch_scs        = std::get<1>(GetParam());
    nof_td_occasions = is_long_preamble(format) ? 1 : std::get<2>(GetParam());

    std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory_fftw_fast();
    ASSERT_NE(dft_factory, nullptr) << "No DFT factory is available";

    std::shared_ptr<ofdm_prach_demodulator_factory> cpu_factory =
        create_ofdm_prach_demodulator_factory_sw(dft_factory, srate, fr);
    ASSERT_NE(cpu_factory, nullptr);

    cpu_demodulator = cpu_factory->create();
    ASSERT_NE(cpu_demodulator, nullptr);

    // The accelerated demodulator hands an occasion the GPU refuses to the spy, so the case tells a
    // demodulation on the GPU from one that fell back.
    auto spy        = std::make_unique<prach_demodulator_fallback_spy>(cpu_factory->create());
    fallback_spy    = spy.get();
    gpu_demodulator = create_cuda_ofdm_prach_demodulator(srate, std::move(spy));
  }

  sampling_rate                           srate = sampling_rate::from_MHz(30.72);
  prach_format_type                       format;
  subcarrier_spacing                      pusch_scs;
  unsigned                                nof_td_occasions;
  std::unique_ptr<ofdm_prach_demodulator> cpu_demodulator;
  std::unique_ptr<ofdm_prach_demodulator> gpu_demodulator;
  prach_demodulator_fallback_spy*         fallback_spy = nullptr;
};

} // namespace

TEST_P(PrachDemodulatorCudaFixture, DemodulatesAnOccasionAsTheCpuDoes)
{
  ASSERT_NE(gpu_demodulator, nullptr) << "No CUDA device is available for the PRACH demodulator";

  ofdm_prach_demodulator::configuration config = {.slot             = slot_point(to_numerology_value(pusch_scs), 0),
                                                  .format           = format,
                                                  .nof_td_occasions = nof_td_occasions,
                                                  .nof_fd_occasions = nof_fd_occasions,
                                                  .start_symbol     = start_symbol,
                                                  .rb_offset        = rb_offset,
                                                  .nof_prb_ul_grid  = nof_prb_ul_grid,
                                                  .port             = port};

  // The receive window holds every occasion of the slot.
  unsigned nof_samples = 0;
  for (unsigned i_td_occasion = 0; i_td_occasion != nof_td_occasions; ++i_td_occasion) {
    prach_occasion_geometry geometry = get_prach_occasion_geometry(config, srate, i_td_occasion);
    nof_samples                      = std::max(nof_samples, geometry.sample_offset + geometry.nof_samples);
  }
  if (is_short_preamble(format)) {
    nof_samples = std::max<unsigned>(
        nof_samples,
        get_prach_window_duration(format, pusch_scs, start_symbol, nof_td_occasions).to_samples(srate.to_Hz()));
  }

  std::mt19937                           rgen(0);
  std::uniform_int_distribution<int16_t> dist(-10000, 10000);
  std::vector<ci16_t>                    input(nof_samples);
  std::generate(input.begin(), input.end(), [&dist, &rgen]() { return ci16_t(dist(rgen), dist(rgen)); });

  std::unique_ptr<prach_buffer> cpu_buffer = make_buffer(format, nof_td_occasions, nof_fd_occasions);
  std::unique_ptr<prach_buffer> gpu_buffer = make_buffer(format, nof_td_occasions, nof_fd_occasions);
  ASSERT_NE(cpu_buffer, nullptr);
  ASSERT_NE(gpu_buffer, nullptr);

  // The occasions of a cell repeat, so the case demodulates the slot twice. The second run reuses
  // the shape of every occasion.
  for (unsigned i_run = 0; i_run != 2; ++i_run) {
    cpu_demodulator->demodulate(*cpu_buffer, input, config);
    gpu_demodulator->demodulate(*gpu_buffer, input, config);

    ASSERT_EQ(fallback_spy->get_nof_demodulations(), 0)
        << "The accelerated demodulator handed the slot of run " << i_run << " to the CPU";

    for (unsigned i_td_occasion = 0; i_td_occasion != nof_td_occasions; ++i_td_occasion) {
      prach_occasion_geometry geometry = get_prach_occasion_geometry(config, srate, i_td_occasion);

      for (unsigned i_fd_occasion = 0; i_fd_occasion != nof_fd_occasions; ++i_fd_occasion) {
        for (unsigned i_symbol = 0; i_symbol != geometry.nof_symbols; ++i_symbol) {
          span<const cbf16_t> expected = cpu_buffer->get_symbol(port, i_td_occasion, i_fd_occasion, i_symbol);
          span<const cbf16_t> produced = gpu_buffer->get_symbol(port, i_td_occasion, i_fd_occasion, i_symbol);
          ASSERT_EQ(produced.size(), expected.size());

          for (unsigned i_subc = 0; i_subc != geometry.sequence_length; ++i_subc) {
            cf_t reference = to_cf(expected[i_subc]);
            cf_t value     = to_cf(produced[i_subc]);
            ASSERT_NEAR(value.real(), reference.real(), subcarrier_tolerance)
                << "run " << i_run << " occasion " << i_td_occasion << "/" << i_fd_occasion << " symbol " << i_symbol
                << " subcarrier " << i_subc;
            ASSERT_NEAR(value.imag(), reference.imag(), subcarrier_tolerance)
                << "run " << i_run << " occasion " << i_td_occasion << "/" << i_fd_occasion << " symbol " << i_symbol
                << " subcarrier " << i_subc;
          }
        }
      }
    }
  }
}

INSTANTIATE_TEST_SUITE_P(PrachDemodulatorCuda,
                         PrachDemodulatorCudaFixture,
                         ::testing::Combine(::testing::Values(prach_format_type::zero,
                                                              prach_format_type::A1,
                                                              prach_format_type::B4,
                                                              prach_format_type::C0),
                                            ::testing::Values(subcarrier_spacing::kHz15, subcarrier_spacing::kHz30),
                                            ::testing::Values(3)));
