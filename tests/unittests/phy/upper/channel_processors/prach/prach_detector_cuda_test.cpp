// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "../../../../../../lib/phy/upper/channel_processors/prach/prach_detector_cuda_impl.h"
#include "ocudu/phy/support/support_factories.h"
#include "ocudu/phy/upper/channel_processors/prach/factories.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_detector.h"
#include "ocudu/phy/upper/channel_processors/prach/prach_generator.h"
#include "ocudu/ran/prach/prach_preamble_information.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/executors/task_worker.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <gtest/gtest.h>
#include <random>

using namespace ocudu;

namespace {

struct test_case {
  prach_format_type        format;
  prach_subcarrier_spacing ra_scs;
  unsigned                 zero_correlation_zone;
  unsigned                 nof_rx_ports;
  unsigned                 target_preamble;
  unsigned                 delay_samples = 0;
};

/// \brief Offload limits that send every occasion to the device, so that the tests compare the
/// accelerated detection rather than the fallback.
///
/// The plan is built on the detecting thread, so that a single occasion already runs on the device.
/// The warm-up has tests of its own below.
///
/// \remark The kernel cache is off, so that a test neither reads nor writes the cache of the user
/// running it and every run compiles the kernels it needs.
const prach_detector_cuda_configuration always_offload = {.min_short_preamble_work = 0,
                                                          .min_long_preamble_work  = 0,
                                                          .kernel_cache_directory  = "none"};

/// \brief Offload limits that send every occasion to the device once the plan of its shape has been
/// built, with \c warmup_executor building it.
prach_detector_cuda_configuration always_offload_warmed(task_executor& warmup_executor)
{
  return {.min_short_preamble_work = 0,
          .min_long_preamble_work  = 0,
          .warmup_executor         = &warmup_executor,
          .kernel_cache_directory  = "none"};
}

std::unique_ptr<prach_buffer> create_test_buffer(const test_case& test)
{
  if (is_long_preamble(test.format)) {
    return create_prach_buffer_long(test.nof_rx_ports, 1);
  }
  return create_prach_buffer_short(test.nof_rx_ports, 1, 1);
}

/// Writes a preamble the detector is expected to find, optionally delayed by a number of samples.
void fill_detectable_preamble(prach_buffer& buffer, const test_case& test)
{
  std::unique_ptr<prach_generator> generator = create_prach_generator_factory_sw()->create();
  prach_generator::configuration   generator_config;
  generator_config.format                = test.format;
  generator_config.root_sequence_index   = 0;
  generator_config.preamble_index        = test.target_preamble;
  generator_config.restricted_set        = restricted_set_config::UNRESTRICTED;
  generator_config.zero_correlation_zone = test.zero_correlation_zone;

  span<const cf_t> sequence    = generator->generate(generator_config);
  unsigned         nof_symbols = is_long_preamble(test.format)
                                     ? get_prach_preamble_long_info(test.format).nof_symbols
                                     : get_prach_preamble_short_info(test.format, test.ra_scs, false).nof_symbols;
  unsigned         dft_size    = is_long_preamble(test.format) ? 1024 : 256;
  unsigned         half        = sequence.size() / 2;

  for (unsigned i_port = 0; i_port != test.nof_rx_ports; ++i_port) {
    for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
      span<cbf16_t> symbol = buffer.get_symbol(i_port, 0, 0, i_symbol);
      for (unsigned i_re = 0; i_re != sequence.size(); ++i_re) {
        // A delay is a linear phase ramp across the sequence.
        int   fft_bin = (i_re < half) ? static_cast<int>(dft_size - half + i_re) : static_cast<int>(i_re - half);
        float phase   = -2.0F * static_cast<float>(M_PI) * static_cast<float>(fft_bin * test.delay_samples) /
                      static_cast<float>(dft_size);
        symbol[i_re] = to_cbf16(sequence[i_re] * std::polar(1.0F, phase));
      }
    }
  }
}

prach_detector::configuration make_detector_config(const test_case& test)
{
  return {.root_sequence_index   = 0,
          .format                = test.format,
          .restricted_set        = restricted_set_config::UNRESTRICTED,
          .zero_correlation_zone = test.zero_correlation_zone,
          .start_preamble_index  = 0,
          .nof_preamble_indices  = 64,
          .ra_scs                = test.ra_scs,
          .nof_rx_ports          = test.nof_rx_ports,
          .slot                  = slot_point(0, 0, 0)};
}

const prach_detection_result::preamble_indication* find_preamble(const prach_detection_result& result,
                                                                 unsigned                      preamble_index)
{
  for (const auto& preamble : result.preambles) {
    if (preamble.preamble_index == preamble_index) {
      return &preamble;
    }
  }
  return nullptr;
}

/// Detector pair used by every test: the generic detector and the accelerated one falling back to an
/// instance of it.
struct detector_pair {
  std::unique_ptr<prach_detector> cpu;
  std::unique_ptr<prach_detector> gpu;
};

detector_pair create_detectors(const prach_detector_cuda_configuration& config)
{
  std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory_fftw_fast();
  if (dft_factory == nullptr) {
    return {};
  }
  std::shared_ptr<prach_generator_factory> generator_factory = create_prach_generator_factory_sw();
  std::shared_ptr<prach_detector_factory>  cpu_factory =
      create_prach_detector_factory_sw(dft_factory, generator_factory);

  std::shared_ptr<prach_detector_factory> gpu_factory =
      create_prach_detector_factory_cuda(cpu_factory, generator_factory, config);
  if (gpu_factory == nullptr) {
    return {};
  }

  return {cpu_factory->create(), gpu_factory->create()};
}

class prach_detector_cuda_fixture : public ::testing::TestWithParam<test_case>
{};

} // namespace

TEST_P(prach_detector_cuda_fixture, matches_cpu_detection_for_known_preamble)
{
  detector_pair detectors = create_detectors(always_offload);
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test   = GetParam();
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);

  prach_detector::configuration config = make_detector_config(test);
  prach_detection_result        cpu    = detectors.cpu->detect(*buffer, config);
  prach_detection_result        gpu    = detectors.gpu->detect(*buffer, config);

  const auto* cpu_preamble = find_preamble(cpu, test.target_preamble);
  const auto* gpu_preamble = find_preamble(gpu, test.target_preamble);
  ASSERT_NE(cpu_preamble, nullptr);
  ASSERT_NE(gpu_preamble, nullptr);
  EXPECT_EQ(cpu_preamble->preamble_index, gpu_preamble->preamble_index);
  EXPECT_EQ(cpu.preambles.size(), gpu.preambles.size());
  EXPECT_NEAR(cpu_preamble->time_advance.to_seconds(), gpu_preamble->time_advance.to_seconds(), 1e-9);
  if (test.delay_samples != 0) {
    EXPECT_GT(cpu_preamble->time_advance.to_seconds(), 0.0);
  }
  // The device accumulates the correlation in a different order than the host, so the comparison
  // scales with the magnitude of the metric, which spans several orders of magnitude across the
  // cases below. The absolute margin is the floor for the small ones.
  EXPECT_NEAR(cpu_preamble->detection_metric,
              gpu_preamble->detection_metric,
              std::max(0.25F, 1.0e-3F * std::abs(cpu_preamble->detection_metric)));
  EXPECT_GT(gpu_preamble->detection_metric, 1.0F);
  EXPECT_NEAR(cpu_preamble->preamble_power_dB, gpu_preamble->preamble_power_dB, 0.3);
  EXPECT_NEAR(cpu.rssi_dB, gpu.rssi_dB, 0.2);
}

TEST(prach_detector_cuda, zero_input_does_not_create_false_preamble)
{
  detector_pair detectors = create_detectors(always_offload);
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 14, 2, 20};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  ASSERT_NE(buffer, nullptr);

  prach_detector::configuration config = make_detector_config(test);
  prach_detection_result        cpu    = detectors.cpu->detect(*buffer, config);
  prach_detection_result        gpu    = detectors.gpu->detect(*buffer, config);

  EXPECT_TRUE(cpu.preambles.empty());
  EXPECT_TRUE(gpu.preambles.empty());
}

/// The accelerated detector must not raise more false alarms than the generic one on the same noise,
/// which the detection threshold alone does not guarantee: the two accumulate the correlation
/// differently.
TEST(prach_detector_cuda, awgn_false_alarm_rate_matches_cpu)
{
  detector_pair detectors = create_detectors(always_offload);
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 0};
  prach_detector::configuration config = make_detector_config(test);

  constexpr unsigned              nof_trials     = 64;
  unsigned                        cpu_detections = 0;
  unsigned                        gpu_detections = 0;
  std::mt19937                    rng(0xc0ffeeu);
  std::normal_distribution<float> noise(0.0F, 0.05F);

  for (unsigned trial = 0; trial != nof_trials; ++trial) {
    std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
    ASSERT_NE(buffer, nullptr);
    unsigned nof_symbols = get_prach_preamble_long_info(test.format).nof_symbols;
    for (unsigned i_port = 0; i_port != test.nof_rx_ports; ++i_port) {
      for (unsigned i_symbol = 0; i_symbol != nof_symbols; ++i_symbol) {
        span<cbf16_t> symbol = buffer->get_symbol(i_port, 0, 0, i_symbol);
        for (unsigned i_re = 0; i_re != prach_constants::LONG_SEQUENCE_LENGTH; ++i_re) {
          symbol[i_re] = to_cbf16(cf_t{noise(rng), noise(rng)});
        }
      }
    }

    cpu_detections += static_cast<unsigned>(detectors.cpu->detect(*buffer, config).preambles.size());
    gpu_detections += static_cast<unsigned>(detectors.gpu->detect(*buffer, config).preambles.size());
  }

  EXPECT_LE(gpu_detections, cpu_detections + 2)
      << "cpu_fa=" << cpu_detections << " gpu_fa=" << gpu_detections << " trials=" << nof_trials;
}

/// The root sequences are generated once per configuration and reused, but only those carrying the
/// requested preambles are generated. A detector that keyed the reuse on the configuration alone
/// would search the second occasion below against the sequences of the first one.
TEST(prach_detector_cuda, narrowed_preamble_range_regenerates_the_root_sequences)
{
  detector_pair detectors = create_detectors(always_offload);
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 40};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);

  // Search every preamble first, so that the whole set of root sequences is the one held.
  prach_detector::configuration full_range = make_detector_config(test);
  ASSERT_NE(find_preamble(detectors.gpu->detect(*buffer, full_range), test.target_preamble), nullptr);

  // Then search a range that starts at a later sequence, which needs a different set.
  prach_detector::configuration narrow_range = full_range;
  narrow_range.start_preamble_index          = 32;
  narrow_range.nof_preamble_indices          = 32;
  prach_detection_result cpu                 = detectors.cpu->detect(*buffer, narrow_range);
  prach_detection_result gpu                 = detectors.gpu->detect(*buffer, narrow_range);

  const auto* cpu_preamble = find_preamble(cpu, test.target_preamble);
  const auto* gpu_preamble = find_preamble(gpu, test.target_preamble);
  ASSERT_NE(cpu_preamble, nullptr);
  ASSERT_NE(gpu_preamble, nullptr);
  EXPECT_EQ(cpu.preambles.size(), gpu.preambles.size());
  EXPECT_NEAR(cpu_preamble->time_advance.to_seconds(), gpu_preamble->time_advance.to_seconds(), 1e-9);
}

/// Occasions below the offload limits are served by the fallback detector, which must produce
/// exactly what the generic detector produces.
TEST(prach_detector_cuda, occasion_below_the_offload_limit_matches_the_generic_detector)
{
  // Limits no occasion in this test can reach.
  detector_pair detectors = create_detectors(
      {.min_short_preamble_work = 4096, .min_long_preamble_work = 4096, .kernel_cache_directory = "none"});
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12, 8};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);

  prach_detector::configuration config = make_detector_config(test);
  prach_detection_result        cpu    = detectors.cpu->detect(*buffer, config);
  prach_detection_result        gpu    = detectors.gpu->detect(*buffer, config);

  ASSERT_EQ(cpu.preambles.size(), gpu.preambles.size());
  const auto* cpu_preamble = find_preamble(cpu, test.target_preamble);
  const auto* gpu_preamble = find_preamble(gpu, test.target_preamble);
  ASSERT_NE(cpu_preamble, nullptr);
  ASSERT_NE(gpu_preamble, nullptr);
  // The fallback is the generic detector, so the results are identical rather than merely close.
  EXPECT_EQ(cpu_preamble->detection_metric, gpu_preamble->detection_metric);
  EXPECT_EQ(cpu_preamble->time_advance.to_seconds(), gpu_preamble->time_advance.to_seconds());
  EXPECT_EQ(cpu.rssi_dB, gpu.rssi_dB);
}

INSTANTIATE_TEST_SUITE_P(cpu_gpu_parity,
                         prach_detector_cuda_fixture,
                         ::testing::Values(
                             // Format 0 / ZCZ 0, the common over-the-air long-preamble profile.
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 0},
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 46},
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12, 8},
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 27, 16},
                             // Non-zero zero-correlation zones, which give the sequences several shifts.
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 1, 2, 12},
                             test_case{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 5, 1, 3, 4},
                             // Short preambles.
                             test_case{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 14, 4, 20},
                             test_case{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 0, 1, 1, 6}));

namespace {

/// Detector pair whose accelerated half is held by its own type, so that the warm-up can be observed.
struct accelerated_pair {
  std::unique_ptr<prach_detector>           cpu;
  std::unique_ptr<prach_detector_cuda_impl> gpu;
};

/// Builds the accelerated detector directly, the way create_prach_detector_factory_cuda() does.
accelerated_pair create_accelerated(const prach_detector_cuda_configuration& config)
{
  std::shared_ptr<dft_processor_factory> dft_factory = create_dft_processor_factory_fftw_fast();
  if (dft_factory == nullptr) {
    return {};
  }
  std::shared_ptr<prach_generator_factory> generator_factory = create_prach_generator_factory_sw();
  std::shared_ptr<prach_detector_factory>  cpu_factory =
      create_prach_detector_factory_sw(dft_factory, generator_factory);

  cuda::cuda_expected<cuda::cuda_stream> stream = cuda::cuda_stream::create(cuda::cuda_stream_priority::high);
  if (!stream.has_value()) {
    return {};
  }

  cuda::vkfft_kernel_cache kernel_cache(cuda::vkfft_kernel_cache::resolve_directory(config.kernel_cache_directory));
  cuda::cuda_expected<cuda::prach_detector_backend> backend =
      cuda::prach_detector_backend::create(std::move(kernel_cache));
  if (!backend.has_value()) {
    return {};
  }

  return {cpu_factory->create(),
          std::make_unique<prach_detector_cuda_impl>(generator_factory->create(),
                                                     cpu_factory->create(),
                                                     std::move(backend.value()),
                                                     std::move(stream.value()),
                                                     config)};
}

} // namespace

TEST(prach_detector_cuda_warmup, first_occasion_of_a_shape_comes_from_the_fallback)
{
  manual_task_worker warmup_worker(4);
  accelerated_pair   detectors = create_accelerated(always_offload_warmed(warmup_worker));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";
  prach_detector_cuda_impl* accelerated = detectors.gpu.get();

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);
  prach_detector::configuration config = make_detector_config(test);

  ASSERT_FALSE(accelerated->is_warm_for(config));

  prach_detection_result reference = detectors.cpu->detect(*buffer, config);
  prach_detection_result first     = detectors.gpu->detect(*buffer, config);

  // Nothing is prepared when the occasion arrives, so it is served by the fallback, which is the
  // generic detector itself and therefore agrees with it exactly (not closely).
  const auto* reference_preamble = find_preamble(reference, test.target_preamble);
  const auto* first_preamble     = find_preamble(first, test.target_preamble);
  ASSERT_NE(reference_preamble, nullptr);
  ASSERT_NE(first_preamble, nullptr);
  EXPECT_EQ(reference_preamble->detection_metric, first_preamble->detection_metric);
  EXPECT_EQ(reference.rssi_dB, first.rssi_dB);

  // The build is waiting on the executor, so running it here is the whole of the warm-up.
  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  ASSERT_TRUE(accelerated->is_warm_for(config));

  // The shape is prepared, so this occasion runs on the device.
  prach_detection_result second          = detectors.gpu->detect(*buffer, config);
  const auto*            second_preamble = find_preamble(second, test.target_preamble);
  ASSERT_NE(second_preamble, nullptr);
  EXPECT_EQ(reference_preamble->preamble_index, second_preamble->preamble_index);
  EXPECT_NEAR(reference_preamble->detection_metric,
              second_preamble->detection_metric,
              std::max(0.25F, 1.0e-3F * std::abs(reference_preamble->detection_metric)));
  EXPECT_NEAR(reference.rssi_dB, second.rssi_dB, 0.2);
}

TEST(prach_detector_cuda_warmup, second_shape_is_prepared_on_its_own)
{
  manual_task_worker warmup_worker(4);
  accelerated_pair   detectors = create_accelerated(always_offload_warmed(warmup_worker));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";
  prach_detector_cuda_impl* accelerated = detectors.gpu.get();

  // The two shapes differ in the inverse DFT size, so they need a plan each.
  test_case long_preamble{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  test_case short_preamble{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 14, 4, 20};

  std::unique_ptr<prach_buffer> long_buffer = create_test_buffer(long_preamble);
  fill_detectable_preamble(*long_buffer, long_preamble);
  prach_detector::configuration long_config = make_detector_config(long_preamble);

  std::unique_ptr<prach_buffer> short_buffer = create_test_buffer(short_preamble);
  fill_detectable_preamble(*short_buffer, short_preamble);
  prach_detector::configuration short_config = make_detector_config(short_preamble);

  detectors.gpu->detect(*long_buffer, long_config);
  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  ASSERT_TRUE(accelerated->is_warm_for(long_config));
  ASSERT_FALSE(accelerated->is_warm_for(short_config));

  // The second shape is not the one the backend holds, so its first occasion goes to the fallback in
  // its own right and agrees with the generic detector exactly.
  prach_detection_result reference          = detectors.cpu->detect(*short_buffer, short_config);
  prach_detection_result first              = detectors.gpu->detect(*short_buffer, short_config);
  const auto*            reference_preamble = find_preamble(reference, short_preamble.target_preamble);
  const auto*            first_preamble     = find_preamble(first, short_preamble.target_preamble);
  ASSERT_NE(reference_preamble, nullptr);
  ASSERT_NE(first_preamble, nullptr);
  EXPECT_EQ(reference_preamble->detection_metric, first_preamble->detection_metric);

  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  ASSERT_TRUE(accelerated->is_warm_for(short_config));

  // The backend holds one plan, so taking the second shape gives up the first. The occasions of the
  // shape that lost it keep being served by the fallback, which still detects the preamble.
  ASSERT_FALSE(accelerated->is_warm_for(long_config));
  prach_detection_result served = detectors.gpu->detect(*long_buffer, long_config);
  EXPECT_NE(find_preamble(served, long_preamble.target_preamble), nullptr);
}

TEST(prach_detector_cuda_warmup, a_shape_is_prepared_once)
{
  manual_task_worker warmup_worker(4);
  accelerated_pair   detectors = create_accelerated(always_offload_warmed(warmup_worker));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";
  prach_detector_cuda_impl* accelerated = detectors.gpu.get();

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);
  prach_detector::configuration config = make_detector_config(test);

  detectors.gpu->detect(*buffer, config);
  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  ASSERT_TRUE(accelerated->is_warm_for(config));

  // Every occasion that follows runs on the device without asking for the shape to be prepared again.
  for (unsigned i_occasion = 0; i_occasion != 4; ++i_occasion) {
    prach_detection_result detection = detectors.gpu->detect(*buffer, config);
    EXPECT_NE(find_preamble(detection, test.target_preamble), nullptr);
    EXPECT_TRUE(accelerated->is_warm_for(config));
    EXPECT_FALSE(warmup_worker.has_pending_tasks());
  }
}

TEST(prach_detector_cuda_warmup, detector_is_destroyed_with_a_plan_being_built)
{
  // A worker of its own runs the build, so that the destructor meets a build it has to wait for.
  task_worker          warmup_worker("prach_warmup", 4);
  task_worker_executor warmup_executor = make_task_executor(warmup_worker);
  accelerated_pair     detectors       = create_accelerated(always_offload_warmed(warmup_executor));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);
  prach_detector::configuration config = make_detector_config(test);

  // The occasion asks for the shape to be prepared and the detector goes away without waiting for it.
  detectors.gpu->detect(*buffer, config);
  detectors.gpu.reset();
}

namespace {

/// Executor that refuses the tasks it is given while it is closed and takes them while it is open.
class closable_executor : public task_executor
{
public:
  bool execute(unique_task task) override { return defer(std::move(task)); }

  bool defer(unique_task task) override
  {
    if (closed) {
      return false;
    }
    pending.push_back(std::move(task));
    return true;
  }

  /// Refuses every task from here on.
  void close() { closed = true; }

  /// Takes every task from here on.
  void open() { closed = false; }

  /// \brief Runs every task the executor holds, in the order the tasks arrived.
  ///
  /// \return True when a task ran, false when the executor held none.
  bool run_pending_tasks()
  {
    if (pending.empty()) {
      return false;
    }
    for (unique_task& task : pending) {
      task();
    }
    pending.clear();
    return true;
  }

private:
  bool                     closed = false;
  std::vector<unique_task> pending;
};

} // namespace

TEST(prach_detector_cuda_warmup, a_queued_build_leaves_no_plan_warm)
{
  manual_task_worker warmup_worker(4);
  accelerated_pair   detectors = create_accelerated(always_offload_warmed(warmup_worker));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     long_test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> long_buffer = create_test_buffer(long_test);
  fill_detectable_preamble(*long_buffer, long_test);
  prach_detector::configuration long_config = make_detector_config(long_test);

  detectors.gpu->detect(*long_buffer, long_config);
  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  ASSERT_TRUE(detectors.gpu->is_warm_for(long_config));

  test_case                     short_test{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 14, 4, 20};
  std::unique_ptr<prach_buffer> short_buffer = create_test_buffer(short_test);
  fill_detectable_preamble(*short_buffer, short_test);
  prach_detector::configuration short_config = make_detector_config(short_test);

  // Queueing the build for the second occasion gives up the plan held for the first, because the
  // build replaces that plan before it can report a failure.
  detectors.gpu->detect(*short_buffer, short_config);
  EXPECT_FALSE(detectors.gpu->is_warm_for(long_config));
  EXPECT_FALSE(detectors.gpu->is_warm_for(short_config));

  ASSERT_TRUE(warmup_worker.run_pending_tasks());
  EXPECT_TRUE(detectors.gpu->is_warm_for(short_config));
}

TEST(prach_detector_cuda_warmup, a_build_the_executor_refused_is_requested_again)
{
  closable_executor warmup_executor;
  accelerated_pair  detectors = create_accelerated(always_offload_warmed(warmup_executor));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);
  prach_detector::configuration config = make_detector_config(test);

  // The executor refuses the first request, so nothing is queued and no plan is warm.
  warmup_executor.close();
  detectors.gpu->detect(*buffer, config);
  ASSERT_FALSE(warmup_executor.run_pending_tasks());
  ASSERT_FALSE(detectors.gpu->is_warm_for(config));

  // A refused request leaves the plan requestable, so the next occasion asks for it again.
  warmup_executor.open();
  detectors.gpu->detect(*buffer, config);
  ASSERT_TRUE(warmup_executor.run_pending_tasks());
  EXPECT_TRUE(detectors.gpu->is_warm_for(config));
}

TEST(prach_detector_cuda_warmup, a_refused_build_leaves_the_plan_the_backend_holds_warm)
{
  closable_executor warmup_executor;
  accelerated_pair  detectors = create_accelerated(always_offload_warmed(warmup_executor));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     long_test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> long_buffer = create_test_buffer(long_test);
  fill_detectable_preamble(*long_buffer, long_test);
  prach_detector::configuration long_config = make_detector_config(long_test);

  detectors.gpu->detect(*long_buffer, long_config);
  ASSERT_TRUE(warmup_executor.run_pending_tasks());
  ASSERT_TRUE(detectors.gpu->is_warm_for(long_config));

  test_case                     short_test{prach_format_type::B4, prach_subcarrier_spacing::kHz30, 14, 4, 20};
  std::unique_ptr<prach_buffer> short_buffer = create_test_buffer(short_test);
  fill_detectable_preamble(*short_buffer, short_test);
  prach_detector::configuration short_config = make_detector_config(short_test);

  // A build the executor refuses never replaces the plan the backend holds, so the first occasion
  // keeps the detector it had.
  warmup_executor.close();
  detectors.gpu->detect(*short_buffer, short_config);
  ASSERT_FALSE(warmup_executor.run_pending_tasks());
  EXPECT_TRUE(detectors.gpu->is_warm_for(long_config));
  EXPECT_FALSE(detectors.gpu->is_warm_for(short_config));
}

TEST(prach_detector_cuda_warmup, a_detector_goes_away_with_a_plan_build_left_in_the_executor)
{
  // Declared before the detector, so that the executor still holds the build when the detector is
  // destroyed, which is the order a stopped worker leaves behind.
  closable_executor warmup_executor;
  accelerated_pair  detectors = create_accelerated(always_offload_warmed(warmup_executor));
  ASSERT_NE(detectors.gpu, nullptr) << "No CUDA device is available for the PRACH detector";

  test_case                     test{prach_format_type::zero, prach_subcarrier_spacing::kHz1_25, 0, 1, 12};
  std::unique_ptr<prach_buffer> buffer = create_test_buffer(test);
  fill_detectable_preamble(*buffer, test);
  prach_detector::configuration config = make_detector_config(test);

  // The occasion asks for the shape to be prepared, and the build stays in the executor.
  detectors.gpu->detect(*buffer, config);
  detectors.gpu.reset();

  // The build the executor still holds runs against a detector that is gone, and leaves it alone.
  EXPECT_TRUE(warmup_executor.run_pending_tasks());
}
