// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ran/precoding_beamforming_composite.h"

namespace ocudu {
namespace fapi_adaptor {

/// \brief Precoding codebook repository.
///
/// The repository stores precoding configurations. A precoding matrix index selects one of them. A configuration
/// contains a precoding matrix and one beam for each of its ports. The channel processors apply the matrix at the
/// upper physical layer. The radio unit applies the beams.
/// \remark The repository starts empty and a CONFIG.request sets its contents, so it must not be read before the
/// cell is configured.
class precoding_codebook_repository
{
public:
  precoding_codebook_repository() = default;

  explicit precoding_codebook_repository(std::vector<precoding_beamforming_composite> repo_) : repo(std::move(repo_))
  {
    ocudu_assert(!repo.empty(), "Empty container");
  }

  /// \brief Sets the precoding configurations that a CONFIG.request carries.
  ///
  /// The channel processors read the repository on the slot path, so the caller must not configure a table while
  /// the cell is running.
  void configure(std::vector<precoding_beamforming_composite> matrices)
  {
    ocudu_assert(!matrices.empty(), "Empty precoding table");
    repo = std::move(matrices);
  }

  /// Returns true if the repository holds no precoding configuration.
  bool empty() const { return repo.empty(); }

  /// Iterators.
  std::vector<precoding_beamforming_composite>::const_iterator begin() const { return repo.begin(); }
  std::vector<precoding_beamforming_composite>::const_iterator end() const { return repo.end(); }

  /// \brief Returns the precoding configuration of the given index.
  ///
  /// Index value must be valid, i.e. a precoding configuration must exist in the repository for that index.
  const precoding_beamforming_composite& get_precoding_config(unsigned index) const;

  /// Returns the number of configurations in the repository.
  unsigned size() const { return repo.size(); }

private:
  std::vector<precoding_beamforming_composite> repo;
};

} // namespace fapi_adaptor
} // namespace ocudu
