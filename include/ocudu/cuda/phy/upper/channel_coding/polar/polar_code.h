// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Polar code of TS 38.212, Section 5.3.1, with the tables the kernels derive from it.

#pragma once

#include "ocudu/cuda/adt/cuda_error.h"
#include <cstdint>

namespace ocudu {
namespace cuda {

/// Longest codeword before rate matching. The standard allows 1024 at most.
constexpr int polar_max_n = 1024;
/// Longest codeword after rate matching to the granted resources.
constexpr int polar_max_e = 8192;
/// Base 2 logarithm of \ref polar_max_n.
constexpr int polar_max_n_log = 10;
/// \brief Upper bound on the number of entries in a decoder schedule.
///
/// The decoder walks a binary tree holding one leaf per codeword position. A leaf contributes one
/// entry, and a node above the leaves contributes at most three, so a tree of \ref polar_max_n
/// leaves never needs four times that many.
constexpr int polar_max_ssc_ops = 4 * polar_max_n;
/// Largest payload the control decoder returns.
constexpr int polar_uci_max_codeblock_payload_bits = polar_max_n;

/// \name Node types of the decoding tree
///
/// The decoder splits the codeword into a binary tree. A node whose leaves are all frozen carries
/// no information and needs no decoding, and a node whose leaves are all unfrozen can be decoded
/// directly from the sign of each ratio. Only the remaining nodes are descended into, which is what
/// makes the decode simplified rather than exhaustive.
/// @{
/// Every leaf below this node is frozen.
constexpr uint8_t polar_node_rate_0 = 0;
/// The leaves below this node are a mixture of frozen and unfrozen.
constexpr uint8_t polar_node_rate_r = 2;
/// No leaf below this node is frozen.
constexpr uint8_t polar_node_rate_1 = 3;
/// @}

/// \name Operations of the decoder schedule
///
/// Building a code walks the tree once and records the operations the decode performs, so that the
/// kernel replays a flat list instead of recursing. The list is held in the \c ssc_op_type,
/// \c ssc_op_stage and \c ssc_op_start fields of \ref polar_code_config.
/// @{
/// Emit the all zero payload of a node whose leaves are all frozen.
constexpr uint8_t polar_ssc_op_rate_0 = 0;
/// Take the payload of a node whose leaves are all unfrozen from the sign of each ratio.
constexpr uint8_t polar_ssc_op_rate_1 = 1;
/// Combine the two halves of a node into the ratios of its left child.
constexpr uint8_t polar_ssc_op_f = 2;
/// Combine the two halves of a node into the ratios of its right child, using the payload the left
/// child has already produced.
constexpr uint8_t polar_ssc_op_g = 3;
/// Merge the payloads of both children into the payload of their parent.
constexpr uint8_t polar_ssc_op_combine = 4;
/// Decode a node that repeats a single bit across all of its leaves.
constexpr uint8_t polar_ssc_op_rep = 5;
/// Decode a node whose leaves carry a single parity check.
constexpr uint8_t polar_ssc_op_spc = 6;
/// The \ref polar_ssc_op_g step for a left child that is all frozen, which needs no payload from
/// that child.
constexpr uint8_t polar_ssc_op_g0 = 7;
/// @}

/// Whether the codeword is interleaved after rate matching, which the uplink applies and the
/// downlink does not.
enum class polar_ibil : uint8_t { not_present = 0, present = 1 };

/// \brief A polar code, together with everything the kernels derive from it once.
///
/// Every field after \c num_frozen is a lookup table that \ref build_polar_code fills in. The
/// tables are what make the structure large, and they are the reason an encoder or a decoder is
/// configured once and reused rather than rebuilt per transmission.
struct polar_code_config {
  /// Payload size, including the checksum and any filler bits.
  int K;
  /// Codeword size after rate matching, which is the number of bits the grant carries.
  int E;
  /// Base 2 logarithm of the largest codeword the channel allows. The uplink uses 10 and the
  /// downlink uses 9.
  int n_max;
  /// Base 2 logarithm of \c N.
  int n;
  /// Codeword size before rate matching.
  int N;
  /// Number of parity check bits, which the standard adds for small payloads only.
  int n_pc;
  /// Number of parity check bits placed by minimum row weight rather than by reliability.
  int n_wm_pc;
  /// Whether the codeword is interleaved after rate matching.
  polar_ibil ibil;
  /// Number of frozen positions, which is \c N minus \c K minus \c n_pc.
  int num_frozen;
  /// One entry per position of the codeword before rate matching, set when the position is frozen.
  uint8_t frozen_mask[polar_max_n];
  /// Positions holding the parity check bits.
  uint16_t pc_set[4];
  /// Node type of every node of the decoding tree, indexed by stage and by starting position. Holds
  /// the polar_node_rate_* values.
  uint8_t node_rate[(polar_max_n_log + 1) * polar_max_n];
  /// Number of entries of the decoder schedule that follow.
  uint16_t nof_ssc_ops;
  /// Operation of each schedule entry. Holds the polar_ssc_op_* values.
  uint8_t ssc_op_type[polar_max_ssc_ops];
  /// Tree stage each schedule entry acts on.
  uint8_t ssc_op_stage[polar_max_ssc_ops];
  /// Starting position each schedule entry acts on.
  uint16_t ssc_op_start[polar_max_ssc_ops];
  /// Sub-block interleaving pattern applied before rate matching.
  uint16_t block_interleaver[polar_max_n];
  /// Channel interleaving pattern, as the input position each output position reads.
  uint16_t ch_input_for_output[polar_max_e];
  /// The same pattern inverted, as the output position each input position feeds.
  uint16_t ch_output_for_input[polar_max_e];
};

/// \brief Builds a polar code, filling in the frozen positions, the interleaving patterns and the
/// decoder schedule.
///
/// \param[in] K     Payload size, including the checksum and any filler bits.
/// \param[in] E     Codeword size after rate matching. Must exceed \c K plus the number of parity
///                  check bits, and must not exceed \ref polar_max_e.
/// \param[in] n_max Base 2 logarithm of the largest codeword the channel allows: 10 for the
///                  uplink, where \c K ranges from 18 to 1023 excluding 26 to 30, and 9 for the
///                  downlink, where \c K ranges from 36 to 164.
/// \param[in] ibil  Whether to interleave the codeword after rate matching.
/// \return The code, or a description of the error.
///
/// \remark The ranges match those the generic polar_code implementation enforces, so a code either
/// implementation accepts is accepted by both.
cuda_expected<polar_code_config> build_polar_code(int K, int E, int n_max, polar_ibil ibil);

} // namespace cuda
} // namespace ocudu
