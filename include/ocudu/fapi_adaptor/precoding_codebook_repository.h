// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/span.h"
#include "ocudu/ran/precoding_beamforming_composite.h"
#include <vector>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Precoding codebook repository.
///
/// The repository stores precoding configurations. A precoding matrix index selects one of them. A configuration
/// contains a precoding matrix and one beam for each of its ports. The channel processors apply the matrix at the
/// upper physical layer. The radio unit applies the beams.
///
/// The index space has two regions. The static entries occupy the lowest indexes and hold the codebook that the
/// antenna topology enumerates, which a CONFIG.request sets while the cell is not running. The dynamic entries
/// follow, and hold the matrices that only exist once a user equipment reports them, which a CONFIG.request sets
/// one at a time while the cell runs.
///
/// \remark The slot path reads the repository without synchronisation. That is safe because \ref reserve sizes the
/// container once and no later call resizes it, so writing one entry never moves another. Writing an entry that a
/// transmission in flight refers to is still a race, which is why the running state only admits writes to dynamic
/// entries.
class precoding_codebook_repository
{
public:
  precoding_codebook_repository() = default;

  explicit precoding_codebook_repository(std::vector<precoding_beamforming_composite> repo_) : repo(std::move(repo_))
  {
    ocudu_assert(!repo.empty(), "Empty container");
    nof_static = repo.size();
  }

  /// \brief Sizes the index space of the cell.
  ///
  /// Runs once, before the cell is configured. No later call changes the size, so the entries never move.
  void reserve(unsigned capacity);

  /// \brief Sets the static entries, which occupy the lowest indexes.
  ///
  /// The caller must not run this while the cell is running.
  void configure(span<const precoding_beamforming_composite> matrices);

  /// \brief Sets one dynamic entry.
  ///
  /// The index must address a dynamic entry, so that the write cannot land on an entry the static codebook owns.
  void configure_entry(unsigned index, const precoding_beamforming_composite& composite);

  /// Returns the number of static entries.
  unsigned get_nof_static_entries() const { return nof_static; }

  /// Returns true if the given index addresses a dynamic entry.
  bool is_dynamic_entry(unsigned index) const { return (index >= nof_static) && (index < repo.size()); }

  /// \brief Returns the precoding configuration of the given index.
  ///
  /// Index value must be valid, i.e. a precoding configuration must exist in the repository for that index.
  const precoding_beamforming_composite& get_precoding_config(unsigned index) const;

  /// Returns the number of indexes the repository can hold.
  unsigned capacity() const { return repo.size(); }

  /// Returns true if the repository holds no precoding configuration.
  bool empty() const { return nof_static == 0; }

private:
  std::vector<precoding_beamforming_composite> repo;
  unsigned                                     nof_static = 0;
};

} // namespace fapi_adaptor
} // namespace ocudu
