// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "lib/scheduler/support/pdsch/pdsch_default_time_allocation.h"
#include "ocudu/adt/format.h"
#include <gtest/gtest.h>

namespace ocudu {

std::ostream& operator<<(std::ostream& os, dmrs_typeA_position dmrs_pos)
{
  switch (dmrs_pos) {
    case dmrs_typeA_position::pos2:
      return os << "pos2";
    case dmrs_typeA_position::pos3:
    default:
      return os << "pos3";
  }
}

std::ostream& operator<<(std::ostream& os, sch_mapping_type mapping)
{
  switch (mapping) {
    case sch_mapping_type::typeA:
      return os << "typeA";
    case sch_mapping_type::typeB:
    default:
      return os << "typeB";
  }
}

} // namespace ocudu

using namespace ocudu;

// Combined parameters.
using pdsch_default_time_allocation_params = std::tuple<unsigned, dmrs_typeA_position>;

static ofdm_symbol_range s_and_len(unsigned start, unsigned dur)
{
  return ofdm_symbol_range(start, start + dur);
}

// Expected values from TS 38.214 Table 5.1.2.1.1-2.
static const std::map<pdsch_default_time_allocation_params, pdsch_time_domain_resource_allocation>
    pdsch_default_time_allocation_A_normal = {
        {{0, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 12)}},
        {{0, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 11)}},
        {{1, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 10)}},
        {{1, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 9)}},
        {{2, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 9)}},
        {{2, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 8)}},
        {{3, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 7)}},
        {{3, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 6)}},
        {{4, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 5)}},
        {{4, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 4)}},
        {{5, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(9, 4)}},
        {{5, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(10, 4)}},
        {{6, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(4, 4)}},
        {{6, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(6, 4)}},
        {{7, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(5, 7)}},
        {{7, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(5, 7)}},
        {{8, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(5, 2)}},
        {{8, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(5, 2)}},
        {{9, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(9, 2)}},
        {{9, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(9, 2)}},
        {{10, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(12, 2)}},
        {{10, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(12, 2)}},
        {{11, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(1, 13)}},
        {{11, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(1, 13)}},
        {{12, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(1, 6)}},
        {{12, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(1, 6)}},
        {{13, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 4)}},
        {{13, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(2, 4)}},
        {{14, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(4, 7)}},
        {{14, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(4, 7)}},
        {{15, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(8, 4)}},
        {{15, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(8, 4)}},
};

// Expected values from TS 38.214 Table 5.1.2.1.1-3.
static const std::map<pdsch_default_time_allocation_params, pdsch_time_domain_resource_allocation>
    pdsch_default_time_allocation_A_extended = {
        {{0, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 6)}},
        {{0, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 5)}},
        {{1, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 10)}},
        {{1, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 9)}},
        {{2, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 9)}},
        {{2, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 8)}},
        {{3, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 7)}},
        {{3, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 6)}},
        {{4, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 5)}},
        {{4, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(3, 4)}},
        {{5, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(6, 4)}},
        {{5, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(8, 2)}},
        {{6, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(4, 4)}},
        {{6, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(6, 4)}},
        {{7, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(5, 6)}},
        {{7, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(5, 6)}},
        {{8, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(5, 2)}},
        {{8, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(5, 2)}},
        {{9, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(9, 2)}},
        {{9, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(9, 2)}},
        {{10, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(10, 2)}},
        {{10, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(10, 2)}},
        {{11, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(1, 11)}},
        {{11, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(1, 11)}},
        {{12, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(1, 6)}},
        {{12, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(1, 6)}},
        {{13, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeA, s_and_len(2, 4)}},
        {{13, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeA, s_and_len(2, 4)}},
        {{14, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(4, 6)}},
        {{14, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(4, 6)}},
        {{15, dmrs_typeA_position::pos2}, {0, sch_mapping_type::typeB, s_and_len(8, 4)}},
        {{15, dmrs_typeA_position::pos3}, {0, sch_mapping_type::typeB, s_and_len(8, 4)}},
};

static pdsch_time_domain_resource_allocation INVALID_PDSCH_TIME_RESOURCE_ALLOCATION = {};

class pdsch_default_time_allocation_test : public ::testing::TestWithParam<pdsch_default_time_allocation_params>
{
protected:
  static pdsch_time_domain_resource_allocation get_expected_A_normal()
  {
    // Get parameter.
    pdsch_default_time_allocation_params param = GetParam();

    // If there is no entry, it is reserved.
    if (pdsch_default_time_allocation_A_normal.count(param) == 0) {
      return INVALID_PDSCH_TIME_RESOURCE_ALLOCATION;
    }

    // Return the expected value.
    return pdsch_default_time_allocation_A_normal.at(param);
  }
  static pdsch_time_domain_resource_allocation get_expected_A_extended()
  {
    // Get parameter.
    pdsch_default_time_allocation_params param = GetParam();

    // If there is no entry, it is reserved.
    if (pdsch_default_time_allocation_A_extended.count(param) == 0) {
      return INVALID_PDSCH_TIME_RESOURCE_ALLOCATION;
    }

    // Return the expected value.
    return pdsch_default_time_allocation_A_extended.at(param);
  }
};

TEST_P(pdsch_default_time_allocation_test, A_normal)
{
  // Get combined parameter.
  pdsch_default_time_allocation_params params = GetParam();

  // Extract parameters.
  unsigned            row_index = std::get<0>(params);
  dmrs_typeA_position dmrs_pos  = std::get<1>(params);

  // Get result.
  pdsch_time_domain_resource_allocation result =
      pdsch_default_time_allocation_default_A_get(cyclic_prefix::NORMAL, row_index, dmrs_pos);

  // Get expected.
  pdsch_time_domain_resource_allocation expected = get_expected_A_normal();

  // Compare with expected.
  ASSERT_EQ(expected, result);
}

TEST_P(pdsch_default_time_allocation_test, A_extended)
{
  // Get combined parameter.
  pdsch_default_time_allocation_params params = GetParam();

  // Extract parameters.
  unsigned            row_index = std::get<0>(params);
  dmrs_typeA_position dmrs_pos  = std::get<1>(params);

  // Get result.
  pdsch_time_domain_resource_allocation result =
      pdsch_default_time_allocation_default_A_get(cyclic_prefix::EXTENDED, row_index, dmrs_pos);

  // Get expected.
  pdsch_time_domain_resource_allocation expected = get_expected_A_extended();

  // Compare with expected.
  ASSERT_EQ(expected, result);
}

// Creates test suite that combines all possible parameters. Denote zero_correlation_zone exceeds the maximum by one.
INSTANTIATE_TEST_SUITE_P(pdsch_default_time_allocation,
                         pdsch_default_time_allocation_test,
                         ::testing::Combine(::testing::Range(0U, 16U),
                                            ::testing::Values(dmrs_typeA_position::pos2, dmrs_typeA_position::pos3)));

// The SIB1 scheduler tries mapping type A resources first, in table order, then mapping type B resources from the
// longest to the shortest, and only those that fit between the Type0-PDCCH occasions and the end of the DL symbols.
TEST(sib1_pdsch_time_resource_candidates, lists_every_fitting_resource_type_A_first_then_longest_type_B)
{
  for (const dmrs_typeA_position dmrs_pos : {dmrs_typeA_position::pos2, dmrs_typeA_position::pos3}) {
    const auto td_list = get_si_rnti_pdsch_time_domain_list(cyclic_prefix::NORMAL, dmrs_pos);
    for (unsigned nof_dl_symbols : {14U, 10U}) {
      for (unsigned min_start = 0; min_start != 14; ++min_start) {
        const auto candidates = get_sib1_pdsch_time_resource_candidates(td_list, min_start, nof_dl_symbols);
        SCOPED_TRACE(fmt::format("dmrs_pos={} nof_dl_symbols={} min_start={}",
                                 dmrs_pos == dmrs_typeA_position::pos2 ? 2 : 3,
                                 nof_dl_symbols,
                                 min_start));

        // Exactly the fitting resources, each once.
        for (unsigned i = 0; i != td_list.size(); ++i) {
          const bool fits = td_list[i].symbols.start() >= min_start and td_list[i].symbols.stop() <= nof_dl_symbols;
          EXPECT_EQ(std::count(candidates.begin(), candidates.end(), i), fits ? 1 : 0) << "row index " << i;
        }

        // Mapping type A in table order, then mapping type B from the longest to the shortest.
        for (unsigned k = 1; k < candidates.size(); ++k) {
          const auto& prev = td_list[candidates[k - 1]];
          const auto& cur  = td_list[candidates[k]];
          if (prev.map_type == sch_mapping_type::typeA) {
            EXPECT_TRUE(cur.map_type == sch_mapping_type::typeB or candidates[k] > candidates[k - 1]);
          } else {
            EXPECT_EQ(cur.map_type, sch_mapping_type::typeB);
            EXPECT_GE(prev.symbols.length(), cur.symbols.length());
          }
        }
      }
    }
  }
}

// After a 2-symbol CORESET#0 occasion starting on symbol 2, no mapping type A resource fits, and a 7-symbol mapping
// type B resource is preferred over row 6 (S=9, L=4), which comes first in the table.
TEST(sib1_pdsch_time_resource_candidates, late_occasion_prefers_a_seven_symbol_type_B_resource)
{
  const auto td_list    = get_si_rnti_pdsch_time_domain_list(cyclic_prefix::NORMAL, dmrs_typeA_position::pos2);
  const auto candidates = get_sib1_pdsch_time_resource_candidates(td_list, 4, 14);
  ASSERT_FALSE(candidates.empty());
  EXPECT_EQ(td_list[candidates.front()].map_type, sch_mapping_type::typeB);
  EXPECT_EQ(td_list[candidates.front()].symbols.length(), 7U);
}
