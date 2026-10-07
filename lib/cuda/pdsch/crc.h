// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief CRC computation and checking on the GPU, as per 3GPP TS 38.212 Section 5.1.
///
/// The transport block chain attaches a checksum when encoding and checks one when decoding,
/// so both halves of the chain call into here.

#pragma once

#include "nr_ldpc_defs.h"
#include <cuda_runtime.h>

// ============================================================================
// CRC Utility Functions
// ============================================================================

/// \brief Compute CRC-24A for transport block
/// \param d_data Device pointer to data bits
/// \param num_bits Number of data bits
/// \param d_crc Output 24-bit CRC (device)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc24a_compute(const uint8_t* d_data, int num_bits, uint32_t* d_crc, cudaStream_t stream);

/// \brief Compute CRC-24A using caller-owned scratch for large byte-aligned blocks.
/// \param d_data Device pointer to data bits
/// \param num_bits Number of data bits
/// \param d_crc Output 24-bit CRC (device)
/// \param d_chunk_crcs Scratch array for per-chunk CRCs
/// \param d_chunk_sizes Scratch array for per-chunk byte counts
/// \param max_chunks Number of entries available in the scratch arrays
/// \param chunk_size_bytes Number of input bytes per chunk
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc24a_compute_with_scratch(const uint8_t* d_data,
                                             int            num_bits,
                                             uint32_t*      d_crc,
                                             uint32_t*      d_chunk_crcs,
                                             int*           d_chunk_sizes,
                                             int            max_chunks,
                                             int            chunk_size_bytes,
                                             cudaStream_t   stream);

/// \brief Compute CRC-24A for multiple transport blocks in one kernel launch
/// \param d_tb_data Device pointer to strided transport block data
/// \param d_crc_out Device pointer to one 24-bit CRC result per transport block
/// \param num_tbs Number of transport blocks
/// \param tb_size_bits Number of payload bits in each transport block
/// \param tb_stride_bytes Stride between transport blocks in bytes
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc24a_compute_batch(const uint8_t* d_tb_data,
                                      uint32_t*      d_crc_out,
                                      int            num_tbs,
                                      int            tb_size_bits,
                                      int            tb_stride_bytes,
                                      cudaStream_t   stream);

/// \brief Compute CRC-24B for code block
/// \param d_data Device pointer to data bits
/// \param num_bits Number of data bits
/// \param d_crc Output 24-bit CRC (device)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc24b_compute(const uint8_t* d_data, int num_bits, uint32_t* d_crc, cudaStream_t stream);

/// \brief Compute CRC-16 for small transport block
/// \param d_data Device pointer to data bits
/// \param num_bits Number of data bits
/// \param d_crc Output 16-bit CRC (device)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc16_compute(const uint8_t* d_data, int num_bits, uint16_t* d_crc, cudaStream_t stream);

/// \brief FUSED CRC-24A compute and attach (saves 1 kernel launch!)
/// \param d_tb_with_crc Device buffer with TB data (CRC will be appended)
/// \param tb_size_bits Number of TB data bits
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc24a_compute_and_attach(uint8_t* d_tb_with_crc, int tb_size_bits, cudaStream_t stream);

/// \brief FUSED CRC-16 compute and attach (saves 1 kernel launch!)
/// \param d_tb_with_crc Device buffer with TB data (CRC will be appended)
/// \param tb_size_bits Number of TB data bits
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc16_compute_and_attach(uint8_t* d_tb_with_crc, int tb_size_bits, cudaStream_t stream);

/// \brief Check CRC-24A on received data
/// \param d_data Device pointer to data+CRC
/// \param num_bits Total bits including CRC
/// \param stream CUDA stream
/// \return 1 if CRC passes, 0 otherwise
int crc24a_check(const uint8_t* d_data, int num_bits, cudaStream_t stream);

/// \brief Check CRC-24B on received code block
/// \param d_data Device pointer to data+CRC
/// \param num_bits Total bits including CRC
/// \param stream CUDA stream
/// \return 1 if CRC passes, 0 otherwise
int crc24b_check(const uint8_t* d_data, int num_bits, cudaStream_t stream);

/// \brief Check CRC-16 on received small transport block
/// \param d_data Device pointer to data+CRC
/// \param num_bits Total bits including CRC
/// \param stream CUDA stream
/// \return 1 if CRC passes, 0 otherwise
int crc16_check(const uint8_t* d_data, int num_bits, cudaStream_t stream);

/// \brief CRC type for batch checking
typedef enum { CRC_TYPE_24A = 0, CRC_TYPE_24B = 1, CRC_TYPE_16 = 2 } crc_type_t;

/// \brief Batch CRC check on packed decoder output
///
/// Checks CRC for multiple codeblocks where data is in packed uint32_t format
/// (LSB first, as output by LDPC decoder). Converts to MSB-first byte format
/// internally for CRC computation.
///
/// \param d_packed_data Device pointer to packed uint32_t decoder output
/// \param words_per_cb Number of uint32_t words per codeblock (stride)
/// \param d_bits_per_cb Device pointer to array of bit counts per CB (including CRC)
/// \param num_cbs Number of codeblocks
/// \param crc_type CRC polynomial type (CRC_TYPE_24A, CRC_TYPE_24B, CRC_TYPE_16)
/// \param d_results Device pointer to output array (1=pass, 0=fail per CB)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc_check_batch_packed(const uint32_t* d_packed_data,
                                        int             words_per_cb,
                                        const int*      d_bits_per_cb,
                                        int             num_cbs,
                                        crc_type_t      crc_type,
                                        int*            d_results,
                                        cudaStream_t    stream);

/// \brief Batch CRC check with uniform bit count
///
/// Optimized version when all CBs have the same bit count.
///
/// \param d_packed_data Device pointer to packed uint32_t decoder output
/// \param words_per_cb Number of uint32_t words per codeblock (stride)
/// \param bits_per_cb Bit count per CB (including CRC), same for all CBs
/// \param num_cbs Number of codeblocks
/// \param crc_type CRC polynomial type
/// \param d_results Device pointer to output array (1=pass, 0=fail per CB)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t crc_check_batch_packed_uniform(const uint32_t* d_packed_data,
                                                int             words_per_cb,
                                                int             bits_per_cb,
                                                int             num_cbs,
                                                crc_type_t      crc_type,
                                                int*            d_results,
                                                cudaStream_t    stream);

/// \brief Initialize CRC lookup tables for CUDA graph compatibility
///
/// Pre-initializes the reflected CRC slicing-by-4 lookup tables in constant memory.
/// Call this before CUDA graph capture to prevent cudaMemcpyToSymbol during capture.
///
/// This is safe to call multiple times; subsequent calls are no-ops.
/// \return true = success, false = failure
bool crc_init_tables(void);
