// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/precoding_codebook_repository.h"
#include "ocudu/ran/beamforming/beam_identifier_helpers.h"
#include "ocudu/ran/precoding/precoding_codebooks.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace fapi_adaptor;

namespace {

/// Returns a precoding configuration that the repository accepts.
precoding_beamforming_composite make_entry(unsigned nof_ports)
{
  precoding_weight_matrix precoding = make_one_layer_one_port(nof_ports, 0);

  return {precoding, get_default_beam_list(precoding.get_nof_ports())};
}

std::vector<precoding_beamforming_composite> make_static_table(unsigned nof_entries, unsigned nof_ports)
{
  return std::vector<precoding_beamforming_composite>(nof_entries, make_entry(nof_ports));
}

} // namespace

TEST(precoding_codebook_repository, static_entries_occupy_the_lowest_indexes)
{
  precoding_codebook_repository repo;
  repo.reserve(16);
  repo.configure(make_static_table(4, 2));

  ASSERT_EQ(4U, repo.get_nof_static_entries());
  ASSERT_EQ(16U, repo.capacity());
  ASSERT_FALSE(repo.empty());
}

TEST(precoding_codebook_repository, indexes_above_the_static_entries_are_dynamic)
{
  precoding_codebook_repository repo;
  repo.reserve(16);
  repo.configure(make_static_table(4, 2));

  ASSERT_FALSE(repo.is_dynamic_entry(0));
  ASSERT_FALSE(repo.is_dynamic_entry(3));
  ASSERT_TRUE(repo.is_dynamic_entry(4));
  ASSERT_TRUE(repo.is_dynamic_entry(15));
  // Past the reserved capacity.
  ASSERT_FALSE(repo.is_dynamic_entry(16));
}

TEST(precoding_codebook_repository, a_dynamic_entry_is_readable_once_configured)
{
  precoding_codebook_repository repo;
  repo.reserve(16);
  repo.configure(make_static_table(4, 2));
  repo.configure_entry(7, make_entry(4));

  ASSERT_EQ(4U, repo.get_precoding_config(7).mimo.get_nof_ports());
  // Configuring a dynamic entry leaves the static ones alone.
  ASSERT_EQ(2U, repo.get_precoding_config(0).mimo.get_nof_ports());
}

TEST(precoding_codebook_repository, the_capacity_does_not_change_when_an_entry_is_configured)
{
  precoding_codebook_repository repo;
  repo.reserve(16);
  repo.configure(make_static_table(4, 2));

  const precoding_beamforming_composite* before = &repo.get_precoding_config(0);
  repo.configure_entry(9, make_entry(4));

  // The slot path reads the table without synchronisation, so a write must not move the entries.
  ASSERT_EQ(16U, repo.capacity());
  ASSERT_EQ(before, &repo.get_precoding_config(0));
}
