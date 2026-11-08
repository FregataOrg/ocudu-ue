// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../../../../lib/ofh/transmitter/sequence_identifier_generator.h"
#include "ocudu/adt/bounded_bitset.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;

TEST(sequence_identifier_generator, generate_consecutive_sequence_number_for_one_exac)
{
  static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC> eaxc_list = {eaxc_id_t{0}};

  sequence_identifier_generator gen;

  unsigned seq_id = gen.generate(eaxc_index_t{0});
  ASSERT_EQ(++seq_id, gen.generate(eaxc_index_t{0}));
}

TEST(sequence_identifier_generator, generate_consecutive_sequence_number_for_different_exac)
{
  static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC> eaxc = {eaxc_id_t{0}, eaxc_id_t{1}, eaxc_id_t{2}, eaxc_id_t{3}};

  sequence_identifier_generator gen;

  static_vector<unsigned, MAX_NOF_SUPPORTED_EAXC> seq_id = {0, 0, 0, 0};
  for (unsigned i = 0; i != MAX_NOF_SUPPORTED_EAXC; ++i) {
    for (unsigned eaxc_index = 0, eaxc_end = eaxc.size(); eaxc_index != eaxc_end; ++eaxc_index) {
      if (i == 0) {
        seq_id[eaxc_index] = gen.generate(eaxc_index_t{static_cast<uint8_t>(eaxc_index)});
        continue;
      }

      ASSERT_EQ(++seq_id[eaxc_index], gen.generate(eaxc_index_t{static_cast<uint8_t>(eaxc_index)}));
    }
  }
}

TEST(sequence_identifier_generator, sequence_id_values_fit_in_one_byte)
{
  static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC> eaxc_list = {eaxc_id_t{0}};

  sequence_identifier_generator gen(255);

  ASSERT_EQ(gen.generate(eaxc_index_t{0}), 255);
  ASSERT_EQ(gen.generate(eaxc_index_t{0}), 0);
}


