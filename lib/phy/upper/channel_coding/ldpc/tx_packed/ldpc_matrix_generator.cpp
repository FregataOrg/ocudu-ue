// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief ldpc_matrix_generator definitions.

#include "ldpc_matrix_generator.h"
#include "ldpc_basegraph_1.h"
#include "ldpc_basegraph_2.h"
#include <cassert>

namespace ldpcrt {

const ldpc_matrix_generator::AllMatrices& ldpc_matrix_generator::getAllMatrices()
{
  // Thread-safe one-time initialization via C++11 magic static.
  // All instances share the same precomputed data (read-only after init).
  static const AllMatrices matrices = [] {
    AllMatrices result{};
    for (uint32_t bg = 1; bg <= ldpc_adj_matrix::NUM_BASE_GRAPHS; ++bg) {
      for (uint32_t zc_idx = 0; zc_idx < ldpc_adj_matrix::NUM_LIFTING_SIZES; ++zc_idx) {
        uint32_t Zc            = ldpc_adj_matrix::all_lifting_sizes_ordered[zc_idx];
        uint32_t iLS           = ldpc_adj_matrix::all_set_indices_ordered_ls[zc_idx];
        result[bg - 1][zc_idx] = computeMatrix(bg, iLS, Zc);
      }
    }
    return result;
  }();
  return matrices;
}

uint32_t ldpc_matrix_generator::getZcIndex(uint32_t Zc)
{
  // O(1) lookup: Zc value -> index in all_lifting_sizes_ordered
  static const auto lut = [] {
    std::array<uint8_t, 385> table{};
    table.fill(0xff);
    for (uint32_t i = 0; i < ldpc_adj_matrix::NUM_LIFTING_SIZES; ++i) {
      table[ldpc_adj_matrix::all_lifting_sizes_ordered[i]] = static_cast<uint8_t>(i);
    }
    return table;
  }();
  assert(Zc <= 384 && lut[Zc] != 0xff);
  return lut[Zc];
}

void ldpc_matrix_generator::precomputeAllMatrices()
{
  // Trigger one-time static initialization (thread-safe via C++11 magic statics)
  getAllMatrices();
}

ldpc_matrix_generator::MatrixConfig
ldpc_matrix_generator::computeMatrix(uint32_t numBaseGraph, uint32_t iLS, uint32_t Zc)
{
  MatrixConfig           result = {};
  const ldpc_base_graph* bg     = (numBaseGraph == 1) ? &H_BG1() : &H_BG2();

  for (uint32_t i = 0; i < bg->size(); i++) {
    const auto& rowVector = (*bg)[i];
    for (uint32_t col = 0; col < rowVector.size(); ++col) {
      int16_t Pij_shiftValue = rowVector[col][iLS + 1] % Zc;

      if (i < ldpc_adj_matrix::MAX_ROWS_INNER && col < ldpc_adj_matrix::MAX_COLS_INNER) {
        result.h_inner[i][col] = Pij_shiftValue;
      }
      if (i >= ldpc_adj_matrix::MAX_ROWS_INNER && col < ldpc_adj_matrix::MAX_COLS_OUTER) {
        result.h_outer[i - ldpc_adj_matrix::MAX_ROWS_INNER][col] = Pij_shiftValue;
      }
    }
  }
  return result;
}

void ldpc_matrix_generator::generatePCM(uint32_t numBaseGraph, uint32_t iLS, uint32_t Zc)
{
  m_current_matrix = &getAllMatrices()[numBaseGraph - 1][getZcIndex(Zc)];
}

} // namespace ldpcrt
