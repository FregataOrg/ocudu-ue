// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/cuda/adt/cuda_stream.h"
#include "ocudu/cuda/adt/gpu_wait_quarantine.h"
#include "ocudu/cuda/phy/support/resource_grid_device_stager.h"
#include "ocudu/cuda/phy/upper/signal_processors/srs/srs_estimator.h"
#include "ocudu/phy/upper/sequence_generators/low_papr_sequence_generator.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_factory.h"
#include <memory>
#include <mutex>
#include <vector>

namespace ocudu {

/// \brief Sounding Reference Signal channel estimator that runs on an NVIDIA GPU.
///
/// The estimate is produced by the accelerated backend when the GPU can produce it, and by the
/// fallback estimator when it cannot. Which of the two ran is not visible to the caller: both
/// report through \ref srs_estimator.
class srs_estimator_cuda_impl : public srs_estimator
{
public:
  srs_estimator_cuda_impl(std::unique_ptr<low_papr_sequence_generator> sequence_generator_,
                          std::unique_ptr<srs_estimator>               fallback_,
                          unsigned                                     max_nof_prb_,
                          const cuda_srs_estimator_configuration&      config_,
                          std::shared_ptr<cuda::gpu_wait_quarantine>   quarantine_ = nullptr);

  ~srs_estimator_cuda_impl() override;

  srs_estimator_cuda_impl(const srs_estimator_cuda_impl&)            = delete;
  srs_estimator_cuda_impl& operator=(const srs_estimator_cuda_impl&) = delete;

  // See interface for documentation.
  srs_estimator_result estimate(const resource_grid_reader& grid, const srs_estimator_configuration& config) override;

  /// Returns true if the estimator holds everything that an accelerated estimate needs.
  bool is_gpu_available() const { return gpu_available; }

  /// Returns the number of estimates that the fallback estimator produced.
  unsigned get_nof_host_fallbacks() const { return nof_host_fallbacks; }

  /// Returns the number of estimates that the forced GPU path dropped.
  unsigned get_nof_dropped_estimates() const { return nof_dropped_estimates; }

  /// Returns the stream that the accelerated estimates are queued on.
  const cuda::cuda_stream& get_stream() const { return stream; }

  /// Returns the number of GPU waits that gave up, in this estimator and in those sharing its quarantine.
  unsigned get_nof_gpu_wait_timeouts() const { return quarantine->get_nof_timeouts(); }

private:
  /// \brief Produces the estimate that the GPU did not.
  ///
  /// \param[in] grid   Grid that the estimate reads.
  /// \param[in] config Sounding that the estimate covers.
  /// \param[in] reason Description of the failure for the log, or nullptr when the GPU was passed
  ///                   over on purpose rather than after a failure.
  srs_estimator_result
  estimate_without_gpu(const resource_grid_reader& grid, const srs_estimator_configuration& config, const char* reason);

  /// Reports, without waiting, whether the GPU may be used, and logs when it may be used again.
  bool is_gpu_usable();

  std::unique_ptr<low_papr_sequence_generator> sequence_generator;
  std::unique_ptr<srs_estimator>               fallback;
  unsigned                                     max_nof_prb;
  cuda_srs_estimator_configuration             config;

  /// Serializes the estimates, which share the stream, the backend and the stager.
  std::mutex estimator_mutex;

  bool                              gpu_available = false;
  cuda::cuda_stream                 stream;
  cuda::srs_estimator_backend       backend;
  cuda::resource_grid_device_stager stager;

  /// Shape that the backend is configured for, so that an estimate of the same shape reuses it.
  std::vector<int> configured_shape;

  /// Sounding sequence of each transmit port, one after another.
  std::vector<cf_t> sequences;

  unsigned nof_host_fallbacks    = 0;
  unsigned nof_dropped_estimates = 0;

  /// Keeps the estimator off the GPU after a GPU wait gave up, until that work has finished.
  std::shared_ptr<cuda::gpu_wait_quarantine> quarantine;
};

/// Returns true if a device that the accelerated estimator can run on is available.
bool is_srs_estimator_cuda_available();

} // namespace ocudu
