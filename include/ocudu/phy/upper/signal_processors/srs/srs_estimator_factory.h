// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ocudulog/logger.h"
#include "ocudu/phy/support/time_alignment_estimator/time_alignment_estimator_factories.h"
#include "ocudu/phy/upper/sequence_generators/sequence_generator_factories.h"
#include "ocudu/phy/upper/signal_processors/srs/doa_estimator_factory.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_configuration_validator.h"
#include <chrono>
#include <memory>

namespace ocudu {

/// Sounding Reference Signal propagation channel estimator factory.
class srs_estimator_factory
{
public:
  /// Default destructor.
  virtual ~srs_estimator_factory() = default;

  /// Creates a Sounding Reference Signal based propagation channel estimator.
  virtual std::unique_ptr<srs_estimator> create() = 0;

  /// Creates a Sounding Reference Signal based propagation channel estimator with logging.
  virtual std::unique_ptr<srs_estimator> create(ocudulog::basic_logger& logger);

  /// Creates a Sounding Reference Signal channel estimator configuration validator.
  virtual std::unique_ptr<srs_estimator_configuration_validator> create_validator() = 0;
};

/// Create a generic SRS propagation channel estimator factory.
std::shared_ptr<srs_estimator_factory>
create_srs_estimator_generic_factory(std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory,
                                     std::shared_ptr<time_alignment_estimator_factory>    ta_estimator_factory,
                                     std::shared_ptr<doa_estimator_factory>               doa_factory,
                                     unsigned                                             max_nof_prb);

/// Creates a Sounding Reference Signal propagation channel estimator pool.
std::shared_ptr<srs_estimator_factory> create_srs_estimator_pool(std::shared_ptr<srs_estimator_factory> base_factory,
                                                                 unsigned max_nof_threads);

/// Configuration of the Sounding Reference Signal channel estimators that run on an NVIDIA GPU.
struct cuda_srs_estimator_configuration {
  /// Identifier of the CUDA device that the estimates run on.
  int device_id = 0;
  /// \brief Set to true to drop an estimate that the GPU does not produce.
  ///
  /// The estimate is handed to the fallback estimator when this is false, which is what a
  /// deployment wants. Dropping it instead keeps a measurement from reporting a figure that the
  /// GPU did not produce, which is what a comparison of the two estimators wants.
  bool force_gpu_path = false;
  /// \brief Set to true to search the time alignment over a window rather than over the whole
  /// correlation.
  ///
  /// The window covers the lags that a cyclic prefix admits, so searching outside it reports a
  /// time alignment that the receiver would not accept.
  bool enable_windowed_correlation = true;
  /// \brief Smallest number of observed pilots that an estimate covers for the GPU to be used.
  ///
  /// An estimate below this size finishes sooner on the host than the copy to the device takes.
  /// Zero accelerates every estimate.
  unsigned min_nof_pilot_re = 4096;
  /// \brief Longest that a slot thread waits for the GPU before treating the work as stuck.
  ///
  /// A healthy estimate finishes well inside a slot. Reaching this bound means that the work is
  /// stuck, and the estimate falls back rather than hold the thread.
  std::chrono::microseconds gpu_wait_timeout{100000};
};

/// \brief Creates a factory of Sounding Reference Signal channel estimators that run on an NVIDIA GPU.
///
/// \param[in] fallback_factory           Factory of the estimators that produce an estimate when the GPU does not.
/// \param[in] sequence_generator_factory Factory of the generators of the sounding sequences.
/// \param[in] max_nof_prb                Largest number of resource blocks that an estimate covers.
/// \param[in] config                     Device, fallback and timing options.
/// \return A factory, or nullptr when the build has no CUDA support or no device is available, in
/// which case the caller uses \c fallback_factory directly.
std::shared_ptr<srs_estimator_factory>
create_srs_estimator_factory_cuda(std::shared_ptr<srs_estimator_factory>               fallback_factory,
                                  std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory,
                                  unsigned                                             max_nof_prb,
                                  const cuda_srs_estimator_configuration&              config = {});

} // namespace ocudu
