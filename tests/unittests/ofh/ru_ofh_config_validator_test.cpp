// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/ofh/compression/compression_params.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;

namespace {

/// Builds a sector configuration with valid compression parameters and the given eAxC lists.
sector_configuration make_sector_config(std::initializer_list<unsigned> prach_eaxc,
                                        std::initializer_list<unsigned> dl_eaxc,
                                        std::initializer_list<unsigned> ul_eaxc)
{
  sector_configuration sector{};
  sector.ul_compression_params    = {compression_type::none, 16};
  sector.dl_compression_params    = {compression_type::none, 16};
  sector.prach_compression_params = {compression_type::none, 16};

  for (auto eaxc : prach_eaxc) {
    sector.prach_eaxc.push_back(ofh::eaxc_id_t{eaxc});
  }
  for (auto eaxc : dl_eaxc) {
    sector.dl_eaxc.push_back(ofh::eaxc_id_t{eaxc});
  }
  for (auto eaxc : ul_eaxc) {
    sector.ul_eaxc.push_back(ofh::eaxc_id_t{eaxc});
  }

  return sector;
}

ru_ofh_configuration make_ru_ofh_config(std::initializer_list<unsigned> prach_eaxc,
                                        std::initializer_list<unsigned> dl_eaxc,
                                        std::initializer_list<unsigned> ul_eaxc)
{
  ru_ofh_configuration config;
  config.sector_configs.emplace_back(make_sector_config(prach_eaxc, dl_eaxc, ul_eaxc));

  return config;
}

} // namespace

TEST(ru_ofh_config_validator, config_with_small_eaxc_ids_is_valid)
{
  EXPECT_TRUE(is_valid_ru_ofh_config(make_ru_ofh_config({4}, {0, 1, 2, 3}, {0, 1, 2, 3})));
}

TEST(ru_ofh_config_validator, config_with_composed_eaxc_ids_exceeding_the_previous_cap_is_valid)
{
  // Composed identifiers of multi-carrier RUs exceed the previous 64-value cap of the eAxC identifier space.
  // The composed identifier exceeds the 64-value cap of the previous eAxC identifier space.
  const eaxc_id_bit_layout layout = EAXC_ID_LAYOUT_2_6_4_4;

  const unsigned prach_eaxc =
      to_eaxc_id(layout, eaxc_id_composition{.du_port_id = 0, .bandsector_id = 1, .cc_id = 2, .ru_port_id = 0}).value();
  const unsigned dl_eaxc0 =
      to_eaxc_id(layout, {.du_port_id = 0, .bandsector_id = 1, .cc_id = 2, .ru_port_id = 1}).value();
  const unsigned dl_eaxc1 =
      to_eaxc_id(layout, {.du_port_id = 0, .bandsector_id = 1, .cc_id = 2, .ru_port_id = 2}).value();
  const unsigned ul_eaxc0 =
      to_eaxc_id(layout, {.du_port_id = 0, .bandsector_id = 1, .cc_id = 3, .ru_port_id = 1}).value();
  const unsigned ul_eaxc1 =
      to_eaxc_id(layout, {.du_port_id = 0, .bandsector_id = 1, .cc_id = 3, .ru_port_id = 2}).value();

  ASSERT_GT(prach_eaxc, 64U);

  EXPECT_TRUE(is_valid_ru_ofh_config(make_ru_ofh_config({prach_eaxc}, {dl_eaxc0, dl_eaxc1}, {ul_eaxc0, ul_eaxc1})));
}

TEST(ru_ofh_config_validator, eaxc_id_of_the_full_identifier_width_is_valid)
{
  EXPECT_TRUE(is_valid_ru_ofh_config(make_ru_ofh_config({0}, {MAX_EAXC_ID_VALUE}, {1, 2})));
}

TEST(ru_ofh_config_validator, eaxc_id_above_the_full_identifier_width_is_invalid)
{
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({0}, {MAX_EAXC_ID_VALUE + 1}, {1})));
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({0}, {1}, {MAX_EAXC_ID_VALUE + 1})));
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({MAX_EAXC_ID_VALUE + 1}, {1}, {2})));
}

TEST(ru_ofh_config_validator, repeated_eaxc_in_a_list_is_invalid)
{
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({0}, {1, 2, 1}, {3, 4})));
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({0}, {1, 2}, {3, 3, 4})));
  EXPECT_FALSE(is_valid_ru_ofh_config(make_ru_ofh_config({0, 0}, {1, 2}, {3, 4})));
}

TEST(ru_ofh_config_validator, eaxc_shared_by_the_uplink_and_prach_lists_is_valid)
{
  // An endpoint supporting mixed numerology can carry PUSCH and PRACH on one eAxC, see O-RAN.WG4.CUS,
  // clause 5.1.3.2.7.
  EXPECT_TRUE(is_valid_ru_ofh_config(make_ru_ofh_config({5}, {0, 1}, {2, 5})));
}

TEST(ru_ofh_config_validator, eaxc_shared_by_the_downlink_and_uplink_lists_is_valid)
{
  // Only the uplink and PRACH reception lists share the sequence identifier space; the downlink list may overlap them.
  EXPECT_TRUE(is_valid_ru_ofh_config(make_ru_ofh_config({4}, {0, 1}, {0, 1})));
}
