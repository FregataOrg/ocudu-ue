// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Transport block encoding interface: CRC attachment, code block segmentation, LDPC
/// encoding, rate matching, interleaving, and scrambling.
///
/// The decoding interface lives in transport_block_decode.h. crc.h is the only header that
/// both interfaces include, and they share no types or state.

#pragma once

#include "crc.h"
#include "ldpc_encoder.h"
#include "nr_ldpc_defs.h"
#include "rate_matching.h"
#include <cuda_runtime.h>

typedef struct tb_encoder_ctx* tb_encoder_handle_t;

/// \brief Transport Block Decoder handle (opaque)
typedef struct {
  int   tb_size_bits;       ///< Transport block size A
  int   num_layers;         ///< Number of layers (for rate matching)
  int   modulation_order;   ///< Q_m (2,4,6,8)
  int   num_allocated_res;  ///< G - number of coded bits
  int   redundancy_version; ///< rv (0-3)
  float code_rate;          ///< Target code rate

  // Scrambling parameters (per 3GPP TS 38.211)
  uint16_t n_RNTI;            ///< Radio Network Temporary Identifier
  uint16_t n_ID;              ///< Scrambling identity (0-1023)
  uint8_t  q;                 ///< Codeword index (0 or 1)
  bool     enable_scrambling; ///< Enable scrambling (default: true for 5G NR)

  // LDPC parameters (from CPU segmenter for consistency)
  int base_graph;      ///< LDPC base graph (1 or 2, 0 = compute internally)
  int num_code_blocks; ///< Number of codeblocks C (0 = compute internally)
  int lifting_size;    ///< Z - LDPC lifting size (0 = compute internally)
  int nof_filler_bits; ///< F - Number of filler bits (0 = compute internally)

  // Rate matching parameters (from CPU segmenter for multi-CB consistency)
  int nof_short_segments; ///< Number of CBs with E_short (0 = compute internally)
  int E_short;            ///< Rate-matched bits for short CBs (0 = compute internally)
  int E_long;             ///< Rate-matched bits for long CBs (0 = compute internally)
} tb_encoder_config_t;
// ============================================================================
// Transport Block Encoder Functions
// ============================================================================

/// \brief Create TB encoder context
/// \param handle Output encoder handle
/// \return Status code
nr_ldpc_status_t tb_encoder_create(tb_encoder_handle_t* handle);

/// \brief Destroy TB encoder context
/// \param handle Encoder handle
void tb_encoder_destroy(tb_encoder_handle_t handle);

/// \brief Configure TB encoder
/// \param handle Encoder handle
/// \param cfg TB encoder configuration
/// \return Status code
nr_ldpc_status_t tb_encoder_configure(tb_encoder_handle_t handle, const tb_encoder_config_t* cfg);

/// \brief Lock encoder into resident RT mode: subsequent configure never allocates.
///
/// Call after startup warmup. Any configure that would need buffers larger than
/// the max preallocation made at create() fails with NR_LDPC_ERROR_INVALID_CONFIG
/// instead of cudaMalloc on the slot path.
void tb_encoder_lock_rt(tb_encoder_handle_t handle);

/// \brief Update only scrambling identity (n_RNTI / n_ID / q) on an already-configured encoder.
///
/// Use when LDPC/RM/mod shape is unchanged (same TBS, Z, F, G, RV, layers, Qm) but the
/// grant RNTI or cell scrambling ID changed. Avoids destroy/recreate of graph caches,
/// LDPC reconfigure, and buffer realloc — the dominant cost of a full tb_encoder_configure
/// on the OTA RAR path (every RA-RNTI / C-RNTI).
///
/// \param handle Encoder handle (must already be configured for the desired encode shape)
/// \param n_RNTI Radio Network Temporary Identifier
/// \param n_ID   Scrambling identity
/// \param q      Codeword index (0 or 1)
/// \return Status code
nr_ldpc_status_t
tb_encoder_reconfigure_scrambling(tb_encoder_handle_t handle, uint16_t n_RNTI, uint16_t n_ID, uint8_t q);

/// \brief Encode a transport block (complete chain)
///
/// Performs: CRC attachment -> Segmentation -> LDPC encoding -> Rate matching
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bits (A bits as uint8_t)
/// \param d_output Device pointer to output (G rate-matched bits as uint8_t)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t
tb_encoder_encode(tb_encoder_handle_t handle, const uint8_t* d_tb_input, uint8_t* d_output, cudaStream_t stream);

/// \brief Get TB encoder output size
/// \param handle Encoder handle
/// \return Output size in bits
int tb_encoder_get_output_bits(tb_encoder_handle_t handle);

/// \brief Get number of code blocks for current TB
/// \param handle Encoder handle
/// \return Number of code blocks
int tb_encoder_get_num_code_blocks(tb_encoder_handle_t handle);

/// \brief Get base graph (1 or 2) for current TB configuration
/// \param handle Encoder handle
/// \return Base graph (1 or 2)
int tb_encoder_get_base_graph(tb_encoder_handle_t handle);

/// \brief Get lifting size (Z) for current TB configuration
/// \param handle Encoder handle
/// \return Lifting size Z
int tb_encoder_get_lifting_size(tb_encoder_handle_t handle);

/// \brief Encode transport block to raw rate-matched bits (no modulation)
///
/// Outputs the full rate-matched scrambled bit stream suitable for bit-level
/// BLER testing. This outputs sum(E_i) bits where E_i is the rate-matched
/// length of each code block.
///
/// Pipeline: TB CRC → CB Seg → CB CRC → LDPC → Rate Match → Scramble → Bits
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bits (A bits as uint8_t)
/// \param d_output Device pointer to output bits (total_E_bits as uint8_t packed bytes)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t
tb_encoder_encode_bits(tb_encoder_handle_t handle, const uint8_t* d_tb_input, uint8_t* d_output, cudaStream_t stream);

/// \brief Get total E bits (sum of all CB rate-matched lengths)
/// \param handle Encoder handle
/// \return Total E bits
int tb_encoder_get_total_E_bits(tb_encoder_handle_t handle);

/// \brief Encode transport block to UNPACKED bits (optional interleaving, NO byte packing)
///
/// This is designed for bits-only interface for PyTorch training loops.
/// Outputs one uint8_t per bit (value 0 or 1), suitable for direct bit-level operations.
///
/// Pipeline: TB CRC → CB Seg → CB CRC → LDPC → Rate Match → [Interleave] → Scramble → Unpacked bits
///
/// Unlike tb_encoder_encode_bits() which outputs packed bytes,
/// this function outputs unpacked bits (with OPTIONAL QAM bit interleaving, but NO byte packing).
/// This matches the full TX chain (optional interleaving + scrambling) but provides unpacked bits output.
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bits (A bits as uint8_t, packed LSB-first)
/// \param d_output Device pointer to output bits (total_E_bits as uint8_t, unpacked, values 0 or 1)
/// \param enable_interleaving Enable QAM bit interleaving (true/false)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_encode_to_unpacked_bits(tb_encoder_handle_t handle,
                                                    const uint8_t*      d_tb_input,
                                                    uint8_t*            d_output,
                                                    bool                enable_interleaving,
                                                    cudaStream_t        stream);

/// \brief Warm up the TB encoder (trigger JIT compilation)
///
/// Runs a dummy encode operation to force CUDA kernel JIT compilation.
/// Call this during initialization to avoid first-call latency during
/// real-time operation.
///
/// \param handle Encoder handle
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_warmup(tb_encoder_handle_t handle, cudaStream_t stream);

/// \brief Encode TB directly to INT8 symbols (ultra-fast fused path)
///
/// Complete TX chain in minimal kernel launches:
///   TB CRC → Segment → CB CRC → LDPC Encode → Rate Match → Scramble → Modulate → INT8
///
/// This is the fastest path for PDSCH TX, eliminating intermediate buffers.
/// Output is INT8 I/Q pairs suitable for direct DAC output or frequency-domain processing.
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bits (A bits as uint8_t)
/// \param d_symbols_int8 Device pointer to output INT8 symbols (2 bytes per symbol: I, Q)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_encode_to_symbols_int8(tb_encoder_handle_t handle,
                                                   const uint8_t*      d_tb_input,
                                                   int8_t*             d_symbols_int8,
                                                   cudaStream_t        stream);

/// \brief Encode TB directly to INT8 symbols using a precomputed device TB CRC.
///
/// This is equivalent to tb_encoder_encode_to_symbols_int8(), but skips the TB
/// CRC compute kernel and uses d_tb_crc as the already computed CRC value. It is
/// intended only for explicit opt-in paths that already have a trustworthy TB
/// CRC available before enqueueing GPU work. The normal PDSCH path keeps the TB
/// CRC computation GPU resident.
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bits (A bits as uint8_t)
/// \param d_tb_crc Device pointer to precomputed TB CRC (uint32_t, low bits used)
/// \param d_symbols_int8 Device pointer to output INT8 symbols (2 bytes per symbol: I, Q)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_encode_to_symbols_int8_precomputed_crc(tb_encoder_handle_t handle,
                                                                   const uint8_t*      d_tb_input,
                                                                   const uint32_t*     d_tb_crc,
                                                                   int8_t*             d_symbols_int8,
                                                                   cudaStream_t        stream);

/// \brief Encode TB directly into a BF16 device resource grid.
///
/// This GPU-resident path performs CRC, segmentation, LDPC, rate matching,
/// interleaving, scrambling, modulation, and real-grid mapping. It avoids the
/// intermediate INT8 symbol buffer and the separate INT8-to-BF16 grid mapper.
///
/// \param handle Encoder handle
/// \param d_tb_input Device pointer to transport block bytes
/// \param d_re_offsets Device pointer to one-port linear RE offsets
/// \param d_grid_bf16 Device pointer to BF16 IQ grid, two uint16_t words per RE
/// \param symbol_offset First symbol in the encoded TB stream to map
/// \param nof_re Number of REs to map
/// \param nof_ports Number of output ports
/// \param nof_layers Number of input layers
/// \param nof_grid_re_per_port Number of REs in one full port grid
/// \param weight_real Real precoding weight
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_encode_to_bf16_grid(tb_encoder_handle_t handle,
                                                const uint8_t*      d_tb_input,
                                                const uint32_t*     d_re_offsets,
                                                uint16_t*           d_grid_bf16,
                                                int                 symbol_offset,
                                                int                 nof_re,
                                                int                 nof_ports,
                                                int                 nof_layers,
                                                int                 nof_grid_re_per_port,
                                                float               weight_real,
                                                cudaStream_t        stream);

// ============================================================================
// Batch Transport Block Encoder Functions
// ============================================================================

/// \brief Batch TB Encoder handle (opaque)
///
/// Processes multiple TBs in a single pipeline execution for higher efficiency.
/// All TBs in a batch must have the same configuration.
typedef struct tb_batch_encoder_ctx* tb_batch_encoder_handle_t;

/// \brief Batch TB Encoder configuration
typedef struct {
  tb_encoder_config_t tb_cfg;         ///< Per-TB config (all TBs in batch use same config)
  int                 max_batch_size; ///< Maximum number of TBs to process in one batch
} tb_batch_encoder_config_t;

/// \brief Create batch TB encoder context
/// \param handle Output encoder handle
/// \return Status code
nr_ldpc_status_t tb_batch_encoder_create(tb_batch_encoder_handle_t* handle);

/// \brief Destroy batch TB encoder context
/// \param handle Encoder handle
void tb_batch_encoder_destroy(tb_batch_encoder_handle_t handle);

/// \brief Configure batch TB encoder
/// \param handle Encoder handle
/// \param cfg Batch encoder configuration
/// \return Status code
nr_ldpc_status_t tb_batch_encoder_configure(tb_batch_encoder_handle_t handle, const tb_batch_encoder_config_t* cfg);

/// \brief Encode a batch of transport blocks (high throughput!)
///
/// Processes multiple TBs in a single pipeline execution:
/// - Single kernel launch for all CRCs (parallel CRC computation)
/// - Single kernel launch for all segmentation
/// - Single LDPC encoder call for all CBs from all TBs
/// - Single rate matching call for all CBs
/// - Single interleave+scramble+pack for all output
///
/// \param handle Batch encoder handle
/// \param d_tb_inputs Device pointer to N contiguous TBs (each tb_size_bits/8 bytes)
/// \param d_outputs Device pointer to N contiguous outputs (each output_bits/8 bytes)
/// \param num_tbs Number of TBs to encode (must be <= max_batch_size)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_batch_encoder_encode(tb_batch_encoder_handle_t handle,
                                         const uint8_t*            d_tb_inputs,
                                         uint8_t*                  d_outputs,
                                         int                       num_tbs,
                                         cudaStream_t              stream);

/// \brief Encode a homogeneous batch of transport blocks to PDSCH INT8 symbols
///
/// This path mirrors tb_encoder_encode_to_symbols_int8() for multiple TBs:
/// TB CRC → Segment → CB CRC → LDPC Encode → RM/Interleave/Scramble/Modulate.
/// The scrambling sequence is restarted for each TB, so all TBs must share the
/// same scrambling configuration.
///
/// \param handle Batch encoder handle
/// \param d_tb_inputs Device pointer to N contiguous TB payloads
/// \param d_symbols_int8 Device pointer to N contiguous symbol outputs
/// \param num_tbs Number of TBs to encode
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_batch_encoder_encode_to_symbols_int8(tb_batch_encoder_handle_t handle,
                                                         const uint8_t*            d_tb_inputs,
                                                         int8_t*                   d_symbols_int8,
                                                         int                       num_tbs,
                                                         cudaStream_t              stream);

/// \brief Get per-TB output size in bits
/// \param handle Batch encoder handle
/// \return Output size per TB in bits
int tb_batch_encoder_get_output_bits(tb_batch_encoder_handle_t handle);

/// \brief Get per-TB input size in bits
/// \param handle Batch encoder handle
/// \return Input TB size in bits
int tb_batch_encoder_get_input_bits(tb_batch_encoder_handle_t handle);
