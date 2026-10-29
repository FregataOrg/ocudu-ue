// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include "ocudu/adt/format.h"

using namespace ocudu;
using namespace fapi_adaptor;

void precoding_codebook_repository::reserve(unsigned capacity)
{
  ocudu_assert(capacity, "Invalid precoding table capacity");
  ocudu_assert(nof_static == 0, "Precoding table resized after it was configured");

  repo.resize(capacity);
}

void precoding_codebook_repository::configure(span<const precoding_beamforming_composite> matrices)
{
  ocudu_assert(!matrices.empty(), "Empty precoding table");
  ocudu_assert(matrices.size() <= repo.size(),
               "Precoding table of {} matrices exceeds the reserved capacity of {}",
               matrices.size(),
               repo.size());

  std::copy(matrices.begin(), matrices.end(), repo.begin());
  nof_static = matrices.size();
}

void precoding_codebook_repository::configure_entry(unsigned index, const precoding_beamforming_composite& composite)
{
  ocudu_assert(is_dynamic_entry(index),
               "Precoding matrix index={} is not a dynamic entry, the table has {} static entries and a capacity of {}",
               index,
               nof_static,
               repo.size());

  repo[index] = composite;
}

const precoding_beamforming_composite& precoding_codebook_repository::get_precoding_config(unsigned index) const
{
  ocudu_assert(index < repo.size(), "Invalid precoding matrix index={}, repository size={}", index, repo.size());
  ocudu_assert(repo[index].mimo.get_nof_layers() != 0, "Invalid precoding matrix index={}", index);

  return repo[index];
}
