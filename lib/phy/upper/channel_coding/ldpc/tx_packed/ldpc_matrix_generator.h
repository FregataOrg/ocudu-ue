// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc_matrix_generator declarations.

#pragma once
#include "ldpc_adj_matrix.h"
#include <array>
#include <cstdint>
#include <vector>

namespace ldpcrt {

// 3D matrix of shift values: rows × columns × lifting-size-sets (replaces ldpccodec::ldpc_base_graph)
using ldpc_base_graph = std::vector<std::vector<std::vector<int32_t>>>;

class ldpc_matrix_generator
{
public:
  static uint32_t constexpr H_ROW_BASEGRAPH1 = 46;
  static uint32_t constexpr H_COL_BASEGRAPH1 = 68;
  static uint32_t constexpr H_ROW_BASEGRAPH2 = 42;
  static uint32_t constexpr H_COL_BASEGRAPH2 = 52;

  void precomputeAllMatrices();
  void generatePCM(uint32_t numBaseGraph, uint32_t iLS, uint32_t Zc);

  // Return pointers to the precomputed matrices
  const auto& getHinner() const { return m_current_matrix->h_inner; }
  const auto& getHouter() const { return m_current_matrix->h_outer; }

private:
  struct MatrixConfig {
    std::array<std::array<int16_t, ldpc_adj_matrix::MAX_COLS_INNER>, ldpc_adj_matrix::MAX_ROWS_INNER> h_inner;
    std::array<std::array<int16_t, ldpc_adj_matrix::MAX_COLS_OUTER>, ldpc_adj_matrix::MAX_ROWS_OUTER> h_outer;
  };

  using AllMatrices =
      std::array<std::array<MatrixConfig, ldpc_adj_matrix::NUM_LIFTING_SIZES>, ldpc_adj_matrix::NUM_BASE_GRAPHS>;
  static const AllMatrices& getAllMatrices();
  static MatrixConfig       computeMatrix(uint32_t numBaseGraph, uint32_t iLS, uint32_t Zc);
  static uint32_t           getZcIndex(uint32_t Zc);

  const MatrixConfig* m_current_matrix = nullptr;
};

} // namespace ldpcrt
