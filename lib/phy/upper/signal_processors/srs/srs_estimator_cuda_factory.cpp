// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "srs_estimator_cuda_impl.h"
#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_factory.h"
#include "ocudu/support/error_handling.h"
#include <memory>
#include <utility>

using namespace ocudu;

namespace {

/// \brief Factory of Sounding Reference Signal channel estimators that run on an NVIDIA GPU.
///
/// Every estimator of one factory shares a quarantine, so a GPU wait that gives up in any of them
/// takes all of them off the GPU until the work that it gave up on has finished.
class srs_estimator_cuda_factory : public srs_estimator_factory
{
public:
  srs_estimator_cuda_factory(std::shared_ptr<srs_estimator_factory>               fallback_factory_,
                             std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory_,
                             unsigned                                             max_nof_prb_,
                             const cuda_srs_estimator_configuration&              config_) :
    fallback_factory(std::move(fallback_factory_)),
    sequence_generator_factory(std::move(sequence_generator_factory_)),
    max_nof_prb(max_nof_prb_),
    config(config_),
    quarantine(std::make_shared<cuda::gpu_wait_quarantine>())
  {
    ocudu_assert(fallback_factory, "Invalid fallback SRS estimator factory");
    ocudu_assert(sequence_generator_factory, "Invalid low PAPR sequence generator factory");
    ocudu_assert(max_nof_prb != 0, "Maximum number of PRB cannot be zero");
  }

  std::unique_ptr<srs_estimator> create() override
  {
    std::unique_ptr<srs_estimator> fallback = fallback_factory->create();
    if (!fallback) {
      return nullptr;
    }

    auto estimator = std::make_unique<srs_estimator_cuda_impl>(
        sequence_generator_factory->create(), std::move(fallback), max_nof_prb, config, quarantine);

    // An estimator that reaches no GPU would hand every estimate to its fallback, so the caller is
    // given the fallback itself instead.
    if (!estimator->is_gpu_available()) {
      return fallback_factory->create();
    }

    return estimator;
  }

  std::unique_ptr<srs_estimator_configuration_validator> create_validator() override
  {
    return fallback_factory->create_validator();
  }

private:
  std::shared_ptr<srs_estimator_factory>               fallback_factory;
  std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory;
  unsigned                                             max_nof_prb;
  cuda_srs_estimator_configuration                     config;
  std::shared_ptr<cuda::gpu_wait_quarantine>           quarantine;
};

} // namespace

std::shared_ptr<srs_estimator_factory> ocudu::create_srs_estimator_factory_cuda(
    std::shared_ptr<srs_estimator_factory>               fallback_factory,
    std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory,
    unsigned                                             max_nof_prb,
    const cuda_srs_estimator_configuration&              config)
{
  if (!is_srs_estimator_cuda_available()) {
    return nullptr;
  }

  return std::make_shared<srs_estimator_cuda_factory>(
      std::move(fallback_factory), std::move(sequence_generator_factory), max_nof_prb, config);
}
