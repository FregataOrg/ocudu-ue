// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include <memory>

namespace ocudu {
namespace fapi_adaptor {

/// Precoding codebook repository builder.
class precoding_codebook_repository_builder
{
public:
  explicit precoding_codebook_repository_builder(unsigned size) { repository.reserve(size); }

  /// Adds the given precoding matrix to the repository with the given index.
  void add(unsigned index, const precoding_weight_matrix& precoding)
  {
    if (index >= repository.size()) {
      repository.resize(index + 1U);
    }

    repository[index] = precoding;
  }

  /// Builds and returns a precoding codebook repository.
  std::unique_ptr<precoding_codebook_repository> build()
  {
    return std::make_unique<precoding_codebook_repository>(std::move(repository));
  }

private:
  std::vector<precoding_weight_matrix> repository;
};

} // namespace fapi_adaptor
} // namespace ocudu
