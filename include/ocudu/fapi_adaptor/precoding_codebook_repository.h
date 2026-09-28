// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ran/precoding/precoding_weight_matrix.h"

namespace ocudu {
namespace fapi_adaptor {

/// \brief Precoding codebook repository.
///
/// The repository stores precoding matrices. A precoding matrix index selects one of them, and the channel processors
/// apply it at the upper physical layer. The beams that carry its ports travel in the transmission precoding and
/// beamforming PDU, so that the index does not enumerate them.
class precoding_codebook_repository
{
public:
  explicit precoding_codebook_repository(std::vector<precoding_weight_matrix> repo_) : repo(std::move(repo_))
  {
    ocudu_assert(!repo.empty(), "Empty container");
  }

  /// Iterators.
  std::vector<precoding_weight_matrix>::const_iterator begin() const { return repo.begin(); }
  std::vector<precoding_weight_matrix>::const_iterator end() const { return repo.end(); }

  /// \brief Returns the precoding matrix of the given index.
  ///
  /// Index value must be valid, i.e. a precoding matrix must exist in the repository for that index.
  const precoding_weight_matrix& get_precoding_matrix(unsigned index) const;

  /// Returns the number of matrices in the repository.
  unsigned size() const { return repo.size(); }

private:
  std::vector<precoding_weight_matrix> repo;
};

} // namespace fapi_adaptor
} // namespace ocudu
