// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief CUDA-accelerated 5G NR polar coding primitives, as per 3GPP TS 38.212 section 5.3.1.
///
/// The polar code carries the uplink control payloads that are too long for the short block codes,
/// and the encoder here is also usable for the downlink control channel.
///
/// A caller creates 1 handle, configures it with a code, and then encodes or decodes on that
/// handle. Building a code is expensive because the frozen bit positions and the decoder schedule
/// are derived once and then stored, so a handle is meant to be reused across transmissions of the same
/// shape rather than created per transmission.

#pragma once

#include "nr_ldpc_defs.h"
#include <cuda_fp16.h>
#include <cuda_runtime.h>
#include <stdint.h>

/// Longest codeword before rate matching. The standard allows 1024 at most.
#define POLAR_MAX_N 1024
/// Longest codeword after rate matching to the granted resources.
#define POLAR_MAX_E 8192
/// Base 2 logarithm of \ref POLAR_MAX_N.
#define POLAR_MAX_N_LOG 10
/// Upper bound on the number of entries in a decoder schedule. The decoder walks a binary tree
/// holding 1 leaf per codeword position. A leaf contributes 1 entry, and a node above the leaves
/// contributes at most 3, so a tree of \ref POLAR_MAX_N leaves never needs 4 times that many.
#define POLAR_MAX_SSC_OPS (4 * POLAR_MAX_N)
/// Largest payload the control decoder returns.
#define POLAR_UCI_MAX_CODEBLOCK_PAYLOAD_BITS POLAR_MAX_N

/// \name Node types of the decoding tree
///
/// The decoder splits the codeword into a binary tree. A node whose leaves are all frozen carries
/// no information and needs no decoding, and a node whose leaves are all unfrozen can be decoded
/// directly from the sign of each ratio. Only the remaining nodes are descended into, which is what
/// makes the decode simplified rather than exhaustive.
/// @{
/// Every leaf below this node is frozen.
#define POLAR_NODE_RATE_0 0
/// The leaves below this node are a mixture of frozen and unfrozen.
#define POLAR_NODE_RATE_R 2
/// No leaf below this node is frozen.
#define POLAR_NODE_RATE_1 3
/// @}

/// \name Operations of the decoder schedule
///
/// Configuring a code walks the tree once and records the operations the decode will perform, so
/// that the kernel replays a flat list instead of recursing. The list is held in the
/// \c ssc_op_type, \c ssc_op_stage and \c ssc_op_start fields of \ref polar_code_config_t.
/// @{
/// Emit the all zero payload of a node whose leaves are all frozen.
#define POLAR_SSC_OP_RATE_0 0
/// Take the payload of a node whose leaves are all unfrozen from the sign of each ratio.
#define POLAR_SSC_OP_RATE_1 1
/// Combine the 2 halves of a node into the ratios of its left child.
#define POLAR_SSC_OP_F 2
/// Combine the 2 halves of a node into the ratios of its right child, using the payload the left
/// child has already produced.
#define POLAR_SSC_OP_G 3
/// Merge the payloads of both children into the payload of their parent.
#define POLAR_SSC_OP_COMBINE 4
/// Decode a node that repeats a single bit across all of its leaves.
#define POLAR_SSC_OP_REP 5
/// Decode a node whose leaves carry a single parity check.
#define POLAR_SSC_OP_SPC 6
/// The \ref POLAR_SSC_OP_G step for a left child that is all frozen, which needs no payload from
/// that child.
#define POLAR_SSC_OP_G0 7
/// @}

/// Whether the codeword is interleaved after rate matching, which the uplink applies and the
/// downlink does not.
typedef enum { POLAR_IBIL_NOT_PRESENT = 0, POLAR_IBIL_PRESENT = 1 } polar_ibil_t;

/// \brief A polar code, together with everything the kernels derive from it once.
///
/// Every field after \c num_frozen is a lookup table that \ref polar_code_configure fills in. The
/// tables are what make the structure large, and they are the reason a handle is configured once
/// and reused rather than rebuilt per transmission.
typedef struct {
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
  /// Whether the codeword is interleaved after rate matching. Holds a \ref polar_ibil_t value.
  int ibil;
  /// Number of frozen positions, which is \c N minus \c K minus \c n_pc.
  int num_frozen;
  /// 1 entry per position of the codeword before rate matching, set when the position is frozen.
  uint8_t frozen_mask[POLAR_MAX_N];
  /// Positions holding the parity check bits.
  uint16_t pc_set[4];
  /// Node type of every node of the decoding tree, indexed by stage and by starting position. Holds
  /// the POLAR_NODE_RATE_* values.
  uint8_t node_rate[(POLAR_MAX_N_LOG + 1) * POLAR_MAX_N];
  /// Number of entries of the decoder schedule that follow.
  uint16_t nof_ssc_ops;
  /// Operation of each schedule entry. Holds the POLAR_SSC_OP_* values.
  uint8_t ssc_op_type[POLAR_MAX_SSC_OPS];
  /// Tree stage each schedule entry acts on.
  uint8_t ssc_op_stage[POLAR_MAX_SSC_OPS];
  /// Starting position each schedule entry acts on.
  uint16_t ssc_op_start[POLAR_MAX_SSC_OPS];
  /// Sub-block interleaving pattern applied before rate matching.
  uint16_t block_interleaver[POLAR_MAX_N];
  /// Channel interleaving pattern, as the input position each output position reads.
  uint16_t ch_input_for_output[POLAR_MAX_E];
  /// The same pattern inverted, as the output position each input position feeds.
  uint16_t ch_output_for_input[POLAR_MAX_E];
} polar_code_config_t;

/// Opaque handle holding a configured code and its device copy.
typedef struct polar_ctx* polar_handle_t;

/// \brief Outcome of decoding 1 control payload.
///
/// \c decoded and \c status answer different questions, and a caller has to test both. See
/// \ref polar_uci_rate_dematch_decode_crc_half.
typedef struct {
  /// The decoded payload, 1 bit per byte. Left as all 1-s when the checksum did not match.
  uint8_t payload[POLAR_UCI_MAX_CODEBLOCK_PAYLOAD_BITS];
  /// Number of payload bits the decoder wrote.
  uint16_t nof_bits;
  /// Set when the checksum matched, which means the payload can be trusted.
  uint8_t status;
  /// Set when the decoder reached a verdict, whether or not the checksum matched.
  uint8_t decoded;
} polar_uci_decode_result_t;

/// \brief Builds a polar code, filling in the frozen positions, the interleaving patterns and the
/// decoder schedule.
///
/// \param[out] cfg   The code to fill in.
/// \param[in]  K     Payload size, including the checksum and any filler bits.
/// \param[in]  E     Codeword size after rate matching. Must exceed \c K plus the number of parity
///                   check bits, and must not exceed \ref POLAR_MAX_E.
/// \param[in]  n_max Base 2 logarithm of the largest codeword the channel allows: 10 for the
///                   uplink, where \c K ranges from 18 to 1023 excluding 26 to 30, and 9 for the
///                   downlink, where \c K ranges from 36 to 164.
/// \param[in]  ibil  Whether to interleave the codeword after rate matching.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if any argument is outside the ranges
///         above.
///
/// \remark The ranges match those the generic polar_code implementation enforces, so a code either
/// implementation accepts is accepted by both.
nr_ldpc_status_t polar_code_configure(polar_code_config_t* cfg, int K, int E, int n_max, polar_ibil_t ibil);

/// \brief Creates a handle and its device side storage.
///
/// \param[out] handle The created handle. Release it with \ref polar_destroy.
/// \return NR_LDPC_SUCCESS, NR_LDPC_ERROR_INVALID_CONFIG if \c handle is null, or
///         NR_LDPC_ERROR_ALLOC_FAILED if the device allocation failed.
nr_ldpc_status_t polar_create(polar_handle_t* handle);

/// \brief Releases a handle and its device side storage. A null handle is ignored.
void polar_destroy(polar_handle_t handle);

/// \brief Loads a code onto a handle, blocking until the device copy has completed.
///
/// \param[in] handle Handle to configure.
/// \param[in] cfg    Code built by \ref polar_code_configure.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if an argument is null or the code
///         sizes are outside the supported range.
nr_ldpc_status_t polar_configure(polar_handle_t handle, const polar_code_config_t* cfg);

/// \brief Loads a code onto a handle without blocking, ordering the copy on a stream.
///
/// \param[in] handle Handle to configure.
/// \param[in] cfg    Code built by \ref polar_code_configure. This function copies it before
///                   returning, so the caller may release it immediately.
/// \param[in] stream Stream the copy is ordered on.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if an argument is null or the code
///         sizes are outside the supported range.
///
/// \remark The copy reads from storage owned by the handle rather than from \c cfg, which is why
/// the caller may release \c cfg at once. That storage is also what the next call overwrites, so a
/// handle must not be reconfigured until the previous copy has completed.
nr_ldpc_status_t polar_configure_async(polar_handle_t handle, const polar_code_config_t* cfg, cudaStream_t stream);

/// \brief Encodes 1 payload and rate matches it, in a single launch.
///
/// \param[in]  handle   Handle carrying the code to encode with.
/// \param[out] d_output Rate matched codeword in device memory, 1 bit per byte, of \c E bytes.
/// \param[in]  d_input  Payload in device memory, 1 bit per byte, already placed at the unfrozen
///                      positions of the codeword. The buffer holds \c N bytes, not \c K.
/// \param[in]  stream   Stream the work is enqueued on.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if an argument is null.
///
/// \remark The input is the placed vector rather than the payload, so the caller performs the
/// placement. The generic polar_allocator produces exactly this layout.
///
/// \remark The launch is asynchronous. The output is readable once the stream has been
/// synchronised.
nr_ldpc_status_t
polar_encode_rate_match_u8(polar_handle_t handle, uint8_t* d_output, const uint8_t* d_input, cudaStream_t stream);

/// \brief Rate dematches and decodes 1 codeword, without checking a checksum.
///
/// \param[in]  handle   Handle carrying the code to decode with.
/// \param[out] d_output Decoded bits in device memory, 1 bit per byte, of \c N bytes.
/// \param[in]  d_input  Log-likelihood ratios in device memory, of \c E entries.
/// \param[in]  stream   Stream the work is enqueued on.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if an argument is null.
///
/// \remark For the uplink control channel use \ref polar_uci_rate_dematch_decode_crc_half instead,
/// which also removes the filler bits and verifies the checksum.
nr_ldpc_status_t
polar_rate_dematch_decode_half(polar_handle_t handle, uint8_t* d_output, const __half* d_input, cudaStream_t stream);

/// \brief Rate dematches, decodes and checks 1 uplink control payload, in a single launch.
///
/// Removes the filler bits the payload was padded with, verifies the checksum, and reports both the
/// payload and whether it can be trusted.
///
/// \param[in]  handle           Handle carrying the code to decode with.
/// \param[out] d_result         Outcome in device memory. \c decoded reports that the decoder
///                              reached a verdict, and \c status reports that the checksum matched.
///                              A payload whose checksum did not match is left as all 1-s.
/// \param[in]  d_input          Log-likelihood ratios in device memory, of \c E entries.
/// \param[in]  nof_payload_bits Payload size, excluding the filler bits and the checksum.
/// \param[in]  nof_filler_bits  Number of filler bits the payload was padded with.
/// \param[in]  crc_order        Checksum size, either 6 or 11 bits.
/// \param[in]  stream           Stream the work is enqueued on.
/// \return NR_LDPC_SUCCESS, or NR_LDPC_ERROR_INVALID_CONFIG if an argument is null, the checksum
///         size is neither 6 nor 11, or the 3 sizes do not add up to the \c K the handle was
///         configured with.
///
/// \remark The 3 sizes must satisfy K = nof_payload_bits + nof_filler_bits + crc_order. This
/// function checks that before launching, because a mismatch would otherwise be read as a corrupted
/// payload rather than as a configuration error.
///
/// \remark The launch is asynchronous. The result is readable once the stream has been
/// synchronised.
nr_ldpc_status_t polar_uci_rate_dematch_decode_crc_half(polar_handle_t             handle,
                                                        polar_uci_decode_result_t* d_result,
                                                        const __half*              d_input,
                                                        int                        nof_payload_bits,
                                                        int                        nof_filler_bits,
                                                        int                        crc_order,
                                                        cudaStream_t               stream);
