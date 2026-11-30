// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ofh/ofh_eaxc_formatters.h"
#include <gtest/gtest.h>

using namespace ocudu;
using namespace ofh;

static_assert(EAXC_ID_WIDTH == 16);

namespace {
/// Builds an eAxC identifier composition with the given subfield values.
constexpr eaxc_id_composition
make_composition(unsigned du_port_id, unsigned bandsector_id, unsigned cc_id, unsigned ru_port_id)
{
  return eaxc_id_composition{
      .du_port_id = du_port_id, .bandsector_id = bandsector_id, .cc_id = cc_id, .ru_port_id = ru_port_id};
}
} // namespace

TEST(ofh_eaxc, predefined_layouts_are_valid)
{
  static_assert(is_valid_eaxc_id_bit_layout(EAXC_ID_LAYOUT_2_6_4_4));
  static_assert(is_valid_eaxc_id_bit_layout(EAXC_ID_LAYOUT_4_2_4_6));

  EXPECT_TRUE(is_valid_eaxc_id_bit_layout(EAXC_ID_LAYOUT_2_6_4_4));
  EXPECT_TRUE(is_valid_eaxc_id_bit_layout(EAXC_ID_LAYOUT_4_2_4_6));
}

TEST(ofh_eaxc, layout_with_wrong_width_sum_is_invalid)
{
  const eaxc_id_bit_layout layout{1, 6, 4, 4};

  EXPECT_FALSE(is_valid_eaxc_id_bit_layout(layout));
}

TEST(ofh_eaxc, layout_with_width_sum_wrapping_around_is_invalid)
{
  const eaxc_id_bit_layout layout{4294967295u, 17, 0, 0};

  EXPECT_FALSE(is_valid_eaxc_id_bit_layout(layout));
}

TEST(ofh_eaxc, to_eaxc_id_with_2_6_4_4_layout)
{
  const eaxc_id_bit_layout layout = EAXC_ID_LAYOUT_2_6_4_4;

  // The RU Port ID occupies the four least significant bits.
  EXPECT_EQ(0x0000U, to_eaxc_id(layout, make_composition(0, 0, 0, 0)).value());
  EXPECT_EQ(0x0005U, to_eaxc_id(layout, make_composition(0, 0, 0, 5)).value());
  // The CC ID occupies bits [7:4].
  EXPECT_EQ(0x0010U, to_eaxc_id(layout, make_composition(0, 0, 1, 0)).value());
  // The BandSector ID occupies bits [13:8].
  EXPECT_EQ(0x0100U, to_eaxc_id(layout, make_composition(0, 1, 0, 0)).value());
  // The DU Port ID occupies bits [15:14].
  EXPECT_EQ(0x4000U, to_eaxc_id(layout, make_composition(1, 0, 0, 0)).value());
  // Combination of every subfield.
  EXPECT_EQ(0x4115U, to_eaxc_id(layout, make_composition(1, 1, 1, 5)).value());
}

TEST(ofh_eaxc, to_eaxc_id_with_4_2_4_6_layout)
{
  const eaxc_id_bit_layout layout = EAXC_ID_LAYOUT_4_2_4_6;

  // The RU Port ID occupies bits [5:0], the CC ID bits [9:6], the BandSector ID bits [11:10] and the DU Port ID bits
  // [15:12].
  EXPECT_EQ(0x0021U, to_eaxc_id(layout, make_composition(0, 0, 0, 33)).value());
  EXPECT_EQ(0x0040U, to_eaxc_id(layout, make_composition(0, 0, 1, 0)).value());
  EXPECT_EQ(0x0400U, to_eaxc_id(layout, make_composition(0, 1, 0, 0)).value());
  EXPECT_EQ(0x5000U, to_eaxc_id(layout, make_composition(5, 0, 0, 0)).value());
}

TEST(ofh_eaxc, composed_identifier_covers_the_full_id_range)
{
  const eaxc_id_bit_layout layout = EAXC_ID_LAYOUT_2_6_4_4;

  EXPECT_EQ(MAX_EAXC_ID_VALUE, to_eaxc_id(layout, make_composition(3, 63, 15, 15)).value());
}

TEST(ofh_eaxc, out_of_range_subfield_values_do_not_bleed_into_adjacent_subfields)
{
  const eaxc_id_bit_layout layout = EAXC_ID_LAYOUT_2_6_4_4;

  EXPECT_EQ(0x0005U, to_eaxc_id(layout, make_composition(4, 64, 16, 5)).value());
  EXPECT_EQ(0x4115U, to_eaxc_id(layout, make_composition(0x101, 0x41, 0x11, 5)).value());
}

TEST(ofh_eaxc, position_of_eaxc_in_list_returns_nullopt_when_not_found)
{
  const std::vector<eaxc_id_t> eaxc_list = {eaxc_id_t{7}, eaxc_id_t{3}, eaxc_id_t{9}};

  EXPECT_EQ(0U, position_of_eaxc_in_list(eaxc_list, eaxc_id_t{7}).value());
  EXPECT_EQ(2U, position_of_eaxc_in_list(eaxc_list, eaxc_id_t{9}).value());
  EXPECT_FALSE(position_of_eaxc_in_list(eaxc_list, eaxc_id_t{42}).has_value());
}

TEST(ofh_eaxc, subfield_fit_check)
{
  EXPECT_TRUE(fits_in_eaxc_id_subfield(15, 4));
  EXPECT_FALSE(fits_in_eaxc_id_subfield(16, 4));
  EXPECT_TRUE(fits_in_eaxc_id_subfield(0, 0));
  EXPECT_FALSE(fits_in_eaxc_id_subfield(1, 0));
}

TEST(ofh_eaxc, layout_formatter_prints_subfield_widths)
{
  EXPECT_EQ("2/6/4/4", fmt::format("{}", EAXC_ID_LAYOUT_2_6_4_4));
  EXPECT_EQ("4/2/4/6", fmt::format("{}", EAXC_ID_LAYOUT_4_2_4_6));
}

TEST(ofh_eaxc, composition_formatter_prints_subfield_values)
{
  EXPECT_EQ("du_port_id=1 bandsector_id=2 cc_id=3 ru_port_id=4", fmt::format("{}", make_composition(1, 2, 3, 4)));
}
