// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../../channel_coding/ldpc/cuda/cuda_rt_utils.h"
#include "ocudu/phy/upper/sequence_generators/low_papr_sequence_generator.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator.h"
#include <memory>
#include <mutex>
#include <srs_estimator.h>
#include <vector>

namespace ocudu {

class pusch_device_grid_reader_cuda;

/// GPU-backed SRS estimator using CUDA kernels with software fallback.
class srs_estimator_cuda_impl : public srs_estimator
{
public:
  srs_estimator_cuda_impl(std::unique_ptr<low_papr_sequence_generator> sequence_generator_,
                          std::unique_ptr<srs_estimator>               fallback_,
                          unsigned                                     max_nof_prb_,
                          bool                                         force_gpu_path_      = false,
                          int                                          cuda_device_id_      = 0,
                          std::shared_ptr<cuda_gpu_wait_quarantine>    gpu_wait_quarantine_ = nullptr);

  ~srs_estimator_cuda_impl() override;

  srs_estimator_cuda_impl(const srs_estimator_cuda_impl&)            = delete;
  srs_estimator_cuda_impl& operator=(const srs_estimator_cuda_impl&) = delete;
  srs_estimator_cuda_impl(srs_estimator_cuda_impl&&)                 = delete;
  srs_estimator_cuda_impl& operator=(srs_estimator_cuda_impl&&)      = delete;

  srs_estimator_result estimate(const resource_grid_reader& grid, const srs_estimator_configuration& config) override;

  bool is_gpu_available() const { return gpu_available; }

  /// Gets the number of estimates handed to the software estimator instead of the GPU.
  unsigned get_nof_host_fallbacks() const { return nof_host_fallbacks; }

  /// Gets the number of estimates that read a device snapshot of a CUDA-visible grid instead of the live grid.
  unsigned get_nof_snapshot_reads() const { return nof_snapshot_reads; }

  /// Gets the number of estimates the forced GPU path dropped because the GPU could not produce them.
  unsigned get_nof_dropped_estimates() const { return nof_dropped_estimates; }

  /// Gets the number of GPU waits that timed out, in this estimator and the estimators sharing its quarantine.
  unsigned get_nof_gpu_wait_timeouts() const { return gpu_wait_quarantine->get_nof_timeouts(); }

  /// Gets the CUDA stream of the estimator.
  void* get_cuda_stream() const { return stream; }

private:
  /// \brief Produces the estimate when the GPU does not.
  ///
  /// Hands the estimate to the software estimator, or, on the forced GPU path, logs the failure and returns an empty
  /// result. \c reason describes the failure for the log; it is \c nullptr when the GPU was skipped on purpose.
  srs_estimator_result
  estimate_without_gpu(const resource_grid_reader& grid, const srs_estimator_configuration& config, const char* reason);

  std::unique_ptr<low_papr_sequence_generator> sequence_generator;
  std::unique_ptr<srs_estimator>               fallback;
  unsigned                                     max_nof_prb;

  bool                   gpu_available  = false;
  bool                   force_gpu_path = false;
  int                    device_id      = 0;
  void*                  stream         = nullptr;
  srs_estimator_handle_t handle         = nullptr;
  std::mutex             estimator_mutex;

  const resource_grid_reader*                    staged_grid_source = nullptr;
  std::unique_ptr<pusch_device_grid_reader_cuda> staged_grid_reader;

  bool                            gpu_configured = false;
  std::vector<int>                last_config_signature;
  std::vector<srs_estimator_cf_t> sequences;

  unsigned nof_host_fallbacks    = 0;
  unsigned nof_dropped_estimates = 0;

  /// Number of estimates that read a device snapshot of a CUDA-visible grid instead of the live grid.
  unsigned nof_snapshot_reads = 0;

  /// Keeps the estimator off the GPU after a GPU wait timed out, until the work that timed out has finished.
  std::shared_ptr<cuda_gpu_wait_quarantine> gpu_wait_quarantine;

  /// Tells, without waiting, whether the GPU can be used. Logs once when it can be used again.
  bool is_gpu_usable();
};

/// Returns true when the CUDA SRS estimator backend can be instantiated.
bool is_srs_estimator_cuda_available();

} // namespace ocudu
