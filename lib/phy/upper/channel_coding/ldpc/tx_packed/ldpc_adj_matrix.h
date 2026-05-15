// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc_adj_matrix declarations.

#pragma once
#include <array>
#include <cstdint>

namespace ldpcrt {

class ldpc_adj_matrix
{
public:
  static constexpr uint32_t MAX_ROWS_INNER    = 4;
  static constexpr uint32_t MAX_ROWS_OUTER    = 42;
  static constexpr uint32_t MAX_COLS_INNER    = 17;
  static constexpr uint32_t MAX_COLS_OUTER    = 9;
  static constexpr uint8_t  INVALID_ENTRY     = 0xff;
  static constexpr uint32_t NUM_LIFTING_SIZES = 51;
  static constexpr uint32_t NUM_BASE_GRAPHS   = 2;

  ldpc_adj_matrix() = default;

  void init(uint32_t baseGraph)
  {
    if (baseGraph == 1) {
      m_h_adj_inner = h_adj_inner_bg1;
      m_h_adj_outer = h_adj_outer_bg1;
      m_deg_inner   = deg_inner_bg1;
      m_deg_outer   = deg_outer_bg1;
    } else {
      m_h_adj_inner = h_adj_inner_bg2;
      m_h_adj_outer = h_adj_outer_bg2;
      m_deg_inner   = deg_inner_bg2;
      m_deg_outer   = deg_outer_bg2;
    }
  }

  auto getAdjInner() const { return m_h_adj_inner; }
  auto getAdjOuter() const { return m_h_adj_outer; }
  auto getDegInner() const { return m_deg_inner; }
  auto getDegOuter() const { return m_deg_outer; }

  inline static const uint32_t all_lifting_sizes_ordered[NUM_LIFTING_SIZES] = {
      384, 352, 320, 288, 256, 240, 224, 208, 192, 176, 160, 144, 128, 120, 112, 104, 96,
      88,  80,  72,  64,  60,  56,  52,  48,  44,  40,  36,  32,  30,  28,  26,  24,  22,
      20,  18,  16,  15,  14,  13,  12,  11,  10,  9,   8,   7,   6,   5,   4,   3,   2};

  inline static const uint32_t all_set_indices_ordered_ls[NUM_LIFTING_SIZES] = {
      1, 5, 2, 4, 0, 7, 3, 6, 1, 5, 2, 4, 0, 7, 3, 6, 1, 5, 2, 4, 0, 7, 3, 6, 1, 5,
      2, 4, 0, 7, 3, 6, 1, 5, 2, 4, 0, 7, 3, 6, 1, 5, 2, 4, 0, 3, 1, 2, 0, 1, 0};

  inline static const uint8_t h_adj_inner_bg1[MAX_ROWS_INNER][MAX_COLS_INNER] = {
      {0, 1, 2, 3, 5, 6, 9, 10, 11, 12, 13, 15, 16, 18, 19, 20, 21},
      {0, 2, 3, 4, 5, 7, 8, 9, 11, 12, 14, 15, 16, 17, 19, 21, INVALID_ENTRY},
      {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 13, 14, 15, 17, 18, 19, 20},
      {0, 1, 3, 4, 6, 7, 8, 10, 11, 12, 13, 14, 16, 17, 18, 20, 21}};
  inline static const uint32_t deg_inner_bg1[MAX_ROWS_INNER]                   = {17, 16, 17, 17};
  inline static const uint8_t  h_adj_inner_bg2[MAX_ROWS_INNER][MAX_COLS_INNER] = {{0,
                                                                                   1,
                                                                                   2,
                                                                                   3,
                                                                                   6,
                                                                                   9,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY},
                                                                                  {0,
                                                                                   3,
                                                                                   4,
                                                                                   5,
                                                                                   6,
                                                                                   7,
                                                                                   8,
                                                                                   9,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY},
                                                                                  {0,
                                                                                   1,
                                                                                   3,
                                                                                   4,
                                                                                   8,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY},
                                                                                  {1,
                                                                                   2,
                                                                                   4,
                                                                                   5,
                                                                                   6,
                                                                                   7,
                                                                                   8,
                                                                                   9,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY,
                                                                                   INVALID_ENTRY}};
  inline static const uint32_t deg_inner_bg2[MAX_ROWS_INNER]                   = {6, 8, 5, 8};
  inline static const uint8_t  h_adj_outer_bg1[MAX_ROWS_OUTER][MAX_COLS_OUTER] = {
      {0, 1, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 3, 12, 16, 21, 22, INVALID_ENTRY, INVALID_ENTRY},
      {0, 6, 10, 11, 13, 17, 18, 20, INVALID_ENTRY},
      {0, 1, 4, 7, 8, 14, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 3, 12, 16, 19, 21, 22, 24},
      {0, 1, 10, 11, 13, 17, 18, 20, INVALID_ENTRY},
      {1, 2, 4, 7, 8, 14, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 12, 16, 21, 22, 23, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 10, 11, 13, 18, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 3, 7, 20, 23, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 12, 15, 16, 17, 21, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 10, 13, 18, 25, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 3, 11, 20, 22, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 14, 16, 17, 21, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 12, 13, 18, 19, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 7, 8, 10, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 3, 9, 11, 22, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 16, 20, 21, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 12, 13, 17, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 2, 10, 18, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 3, 4, 11, 22, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 6, 7, 14, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 2, 4, 15, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 6, 8, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 4, 19, 21, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 14, 18, 25, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 10, 13, 24, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 7, 22, 25, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 12, 14, 24, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 2, 11, 21, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 7, 15, 17, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 6, 12, 22, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 14, 15, 18, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 13, 23, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 9, 10, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 3, 7, 19, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 8, 17, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 3, 9, 18, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 4, 24, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 16, 18, 25, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 7, 9, 22, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 6, 10, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
  };
  inline static const uint32_t deg_outer_bg1[MAX_ROWS_OUTER] = {2, 7, 8, 6, 9, 8, 6, 7, 6, 5, 6, 6, 5, 5,
                                                                5, 5, 5, 5, 4, 4, 5, 4, 4, 3, 4, 4, 4, 4,
                                                                4, 4, 4, 4, 4, 3, 4, 4, 3, 4, 3, 4, 4, 3};
  inline static const uint8_t  h_adj_outer_bg2[MAX_ROWS_OUTER][MAX_COLS_OUTER] = {
      {0, 1, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 5, 7, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 5, 7, 9, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 7, 11, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 8, 10, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 6, 7, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 7, 9, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 3, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 8, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 6, 11, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 10, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 9, 11, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 11, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 6, 7, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 1, 10, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 4, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 8, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 2, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 3, 5, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 2, 9, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 5, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {2, 7, 12, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 6, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 2, 5, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 4, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {2, 5, 7, 9, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 5, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {2, 7, 10, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 12, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 2, 7, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {10, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {0, 7, 12, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {2, 10, 13, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {1, 5, 11, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY, INVALID_ENTRY},
      {INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY},
      {INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY},
      {INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY},
      {INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY,
        INVALID_ENTRY},
  };
  inline static const uint32_t deg_outer_bg2[MAX_ROWS_OUTER] = {3, 5, 5, 5, 3, 4, 4, 4, 3, 4, 4, 3, 4, 4,
                                                                3, 3, 3, 3, 2, 3, 3, 2, 4, 2, 3, 2, 4, 2,
                                                                3, 3, 3, 3, 3, 2, 3, 3, 3, 3, 0, 0, 0, 0};

private:
  const uint8_t (*m_h_adj_inner)[MAX_COLS_INNER] = nullptr;
  const uint8_t (*m_h_adj_outer)[MAX_COLS_OUTER] = nullptr;
  const uint32_t* m_deg_inner                    = nullptr;
  const uint32_t* m_deg_outer                    = nullptr;
};

} // namespace ldpcrt
