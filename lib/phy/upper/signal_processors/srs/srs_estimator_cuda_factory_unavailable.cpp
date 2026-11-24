// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

// Definition used when the build has no CUDA support. It always returns nullptr, so callers can
// call create_srs_estimator_factory_cuda() unconditionally and check the result, instead of
// guarding the call with #ifdef.

#include "ocudu/phy/upper/signal_processors/srs/srs_estimator_factory.h"

using namespace ocudu;

std::shared_ptr<srs_estimator_factory> ocudu::create_srs_estimator_factory_cuda(
    std::shared_ptr<srs_estimator_factory>               fallback_factory,
    std::shared_ptr<low_papr_sequence_generator_factory> sequence_generator_factory,
    unsigned                                             max_nof_prb,
    const cuda_srs_estimator_configuration&              config)
{
  (void)fallback_factory;
  (void)sequence_generator_factory;
  (void)max_nof_prb;
  (void)config;
  return nullptr;
}
