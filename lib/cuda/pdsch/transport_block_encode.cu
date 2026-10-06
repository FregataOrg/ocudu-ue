// SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Transport block encoding: CRC attachment, code block segmentation, LDPC encoding,
/// rate matching, bit interleaving and scrambling, as per 3GPP TS 38.212 and TS 38.211.
///
/// The decoding half of the chain lives in transport_block_decode.cu. crc.h is the only
/// header that both halves include. The CRC24B tables and helpers here are used only when
/// attaching a checksum; the CRC24A helpers, used when checking one, live with the decoder.

#include "transport_block_encode.h"
#include "ldpc_encoder.h"
#include "pdsch_fused.h"
#include "rate_matching.h"
#include "scrambling.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cuda_fp16.h>
#include <mutex>
#include <new>
#include <vector>

// Optional PDSCH diagnostics can be enabled through the OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS and
// OCUDU_PHY_CUDA_PDSCH_BIT_DIAGNOSTICS compile definitions.

// External CRC table declarations (defined and populated in crc.cu by
// crc_init_tables()). These are consumed by this TU's decoder-side TB-CRC
// kernels (desegment_and_crc_fused_kernel, check_tb_crc*_kernel).
//
// nvcc emits #20044-D ("extern declaration ... treated as a static definition")
// because, with separable compilation OFF, it cannot see crc.cu's definitions at
// compile time. This warning is BENIGN here: at link/load time in the single
// library binary the same-named __constant__ symbols resolve to crc.cu's
// populated tables, and the decoder-side TB CRC is correct at runtime
// (pusch_e2e_pipeline_test: GPU CRC=PASS, TB=MATCH).
//
// DO NOT "fix" this by giving this TU its own local __constant__ copies and
// populating them here: that is a VERIFIED REGRESSION (pusch_e2e_pipeline_test
// goes from GPU 100/100 pass to 0/100, correct bytes but CRC=FAIL). A proper
// fix would move the consuming kernels into crc.cu or enable relocatable device
// code (-rdc=true). Until then the warning is suppressed, not resolved.
#pragma nv_diag_suppress 20044
extern __device__ __constant__ uint32_t CRC24A_TABLE[256];
extern __device__ __constant__ uint32_t CRC24A_S0[256];
extern __device__ __constant__ uint32_t CRC24A_S1[256];
extern __device__ __constant__ uint32_t CRC24A_S2[256];
extern __device__ __constant__ uint32_t CRC24A_S3[256];
extern __device__ __constant__ uint16_t CRC16_TABLE[256];
extern __device__ __constant__ uint32_t CRC16_S0[256];
extern __device__ __constant__ uint32_t CRC16_S1[256];
extern __device__ __constant__ uint32_t CRC16_S2[256];
extern __device__ __constant__ uint32_t CRC16_S3[256];

// Precomputed x^(8*2^i) powers for O(log n) CRC-24A shifting
extern __device__ __constant__ uint32_t CRC24A_X_POWERS[21];
#pragma nv_diag_default 20044

// CRC-24A polynomial (MSB-first): D^24 + D^23 + D^18 + D^17 + D^14 + D^11 + D^10 + D^7 + D^6 + D^5 + D^4 + D^3 + D + 1
#define TB_CRC24A_POLY 0x864CFB
static bool env_flag_enabled_default(const char* name, bool default_value) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return default_value;
    }
    if ((std::strcmp(value, "0") == 0) || (std::strcmp(value, "false") == 0) ||
        (std::strcmp(value, "off") == 0) || (std::strcmp(value, "no") == 0) ||
        (std::strcmp(value, "disabled") == 0)) {
        return false;
    }
    if ((std::strcmp(value, "1") == 0) || (std::strcmp(value, "true") == 0) ||
        (std::strcmp(value, "on") == 0) || (std::strcmp(value, "yes") == 0) ||
        (std::strcmp(value, "enabled") == 0)) {
        return true;
    }
    return default_value;
}

static int env_int_default(const char* name, int default_value) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return default_value;
    }
    char* end = nullptr;
    long parsed = std::strtol(value, &end, 10);
    if ((end == value) || (*end != '\0') || (parsed < 0) || (parsed > 1 << 24)) {
        return default_value;
    }
    return static_cast<int>(parsed);
}

static std::mutex& pdsch_cuda_graph_capture_mutex() {
    static std::mutex mutex;
    return mutex;
}

// CRC24B table for CB CRC computation (TX path)
// NOTE: Without separable compilation, extern __device__ doesn't work across .cu files.
// Define and initialize the table directly here.
// CRC24B polynomial: D^24 + D^23 + D^6 + D^5 + D + 1
// In MSB-first notation with leading 1: 0x1800063
// The leading 1 bit (D^24 term) is needed for the table-based algorithm
#define CRC24B_POLY 0x1800063
#define CRC24B_POLY_NO_MSB 0x800063
__device__ __constant__ uint32_t TB_CRC24B_TABLE[256];
__device__ __constant__ uint32_t TB_CRC24B_SLICE0[256];
__device__ __constant__ uint32_t TB_CRC24B_SLICE1[256];
__device__ __constant__ uint32_t TB_CRC24B_SLICE2[256];
__device__ __constant__ uint32_t TB_CRC24B_SLICE3[256];
__device__ __constant__ uint32_t TB_CRC24B_X_POWERS[21];
static bool tb_crc24b_initialized = false;
static void init_tb_crc24b_table() {
    if (tb_crc24b_initialized) return;
    uint32_t h_table[256];
    uint32_t h_slice0[256];
    uint32_t h_slice1[256];
    uint32_t h_slice2[256];
    uint32_t h_slice3[256];
    uint32_t h_x_powers[21];
    for (int i = 0; i < 256; i++) {
        uint32_t crc = (uint32_t)i << 16;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x800000) {
                crc = (crc << 1) ^ CRC24B_POLY;
            } else {
                crc <<= 1;
            }
        }
        h_table[i] = crc & 0xFFFFFF;
    }

    for (int i = 0; i < 256; i++) {
        uint32_t crc = h_table[i];
        h_slice3[i] = crc;
        crc = ((crc << 8) ^ h_table[(crc >> 16) & 0xFF]) & 0xFFFFFF;
        h_slice2[i] = crc;
        crc = ((crc << 8) ^ h_table[(crc >> 16) & 0xFF]) & 0xFFFFFF;
        h_slice1[i] = crc;
        crc = ((crc << 8) ^ h_table[(crc >> 16) & 0xFF]) & 0xFFFFFF;
        h_slice0[i] = crc;
    }

    uint32_t x_8 = 1;
    for (int i = 0; i < 8; i++) {
        if (x_8 & 0x800000) {
            x_8 = ((x_8 << 1) ^ CRC24B_POLY_NO_MSB) & 0xFFFFFF;
        } else {
            x_8 = (x_8 << 1) & 0xFFFFFF;
        }
    }
    h_x_powers[0] = x_8;

    for (int i = 1; i < 21; i++) {
        uint32_t a = h_x_powers[i - 1];
        uint32_t b = h_x_powers[i - 1];
        uint32_t result = 0;
        while (b) {
            if (b & 1) {
                result ^= a;
            }
            b >>= 1;
            if (a & 0x800000) {
                a = ((a << 1) ^ CRC24B_POLY_NO_MSB) & 0xFFFFFF;
            } else {
                a = (a << 1) & 0xFFFFFF;
            }
        }
        h_x_powers[i] = result & 0xFFFFFF;
    }

    cudaMemcpyToSymbol(TB_CRC24B_TABLE, h_table, sizeof(h_table));
    cudaMemcpyToSymbol(TB_CRC24B_SLICE0, h_slice0, sizeof(h_slice0));
    cudaMemcpyToSymbol(TB_CRC24B_SLICE1, h_slice1, sizeof(h_slice1));
    cudaMemcpyToSymbol(TB_CRC24B_SLICE2, h_slice2, sizeof(h_slice2));
    cudaMemcpyToSymbol(TB_CRC24B_SLICE3, h_slice3, sizeof(h_slice3));
    cudaMemcpyToSymbol(TB_CRC24B_X_POWERS, h_x_powers, sizeof(h_x_powers));
    tb_crc24b_initialized = true;
}

__device__ __forceinline__ uint32_t gf24_multiply_crc24b(uint32_t a, uint32_t b) {
    uint32_t result = 0;

    #pragma unroll
    for (int i = 0; i < 24; i++) {
        result ^= (b & 1) ? a : 0;
        b >>= 1;
        if (a & 0x800000) {
            a = ((a << 1) ^ CRC24B_POLY_NO_MSB) & 0xFFFFFF;
        } else {
            a = (a << 1) & 0xFFFFFF;
        }
    }

    return result & 0xFFFFFF;
}

__device__ __forceinline__ uint32_t crc24b_shift_bytes_fast(uint32_t crc, int n_bytes) {
    if (n_bytes == 0 || crc == 0) return crc;

    uint32_t x_power = 0;
    bool first = true;

    for (int i = 0; i < 21 && n_bytes > 0; i++) {
        if (n_bytes & 1) {
            if (first) {
                x_power = TB_CRC24B_X_POWERS[i];
                first = false;
            } else {
                x_power = gf24_multiply_crc24b(x_power, TB_CRC24B_X_POWERS[i]);
            }
        }
        n_bytes >>= 1;
    }

    return first ? crc : gf24_multiply_crc24b(crc, x_power);
}

__device__ __forceinline__ uint32_t crc24b_update_bytes_slicing4(uint32_t crc, const uint8_t* bytes, int num_bytes) {
    int byte_idx = 0;
    for (; byte_idx + 4 <= num_bytes; byte_idx += 4) {
        uint8_t b0 = bytes[byte_idx];
        uint8_t b1 = bytes[byte_idx + 1];
        uint8_t b2 = bytes[byte_idx + 2];
        uint8_t b3 = bytes[byte_idx + 3];
        crc = TB_CRC24B_SLICE0[((crc >> 16) ^ b0) & 0xFF] ^
              TB_CRC24B_SLICE1[((crc >> 8) ^ b1) & 0xFF] ^
              TB_CRC24B_SLICE2[(crc ^ b2) & 0xFF] ^
              TB_CRC24B_SLICE3[b3];
    }

    for (; byte_idx < num_bytes; byte_idx++) {
        uint8_t index = ((crc >> 16) ^ bytes[byte_idx]) & 0xFF;
        crc = ((crc << 8) ^ TB_CRC24B_TABLE[index]) & 0xFFFFFF;
    }

    return crc & 0xFFFFFF;
}

__device__ __forceinline__ uint32_t crc24b_update_bytes_parallel_block(
    const uint8_t* bytes,
    int num_bytes,
    uint32_t* s_warp_crcs,
    int* s_warp_bytes
) {
    const int tid = threadIdx.x;
    const int lane_id = tid & 31;
    const int warp_id = tid >> 5;

    int bytes_per_thread = ((num_bytes + blockDim.x - 1) / blockDim.x + 3) & ~3;
    int my_start = tid * bytes_per_thread;
    int my_end = min(my_start + bytes_per_thread, num_bytes);
    int my_bytes = max(my_end - my_start, 0);

    uint32_t my_crc = 0;
    if (my_bytes > 0) {
        my_crc = crc24b_update_bytes_slicing4(0, bytes + my_start, my_bytes);
    }

    #pragma unroll
    for (int offset = 1; offset < 32; offset <<= 1) {
        uint32_t right_crc = __shfl_down_sync(0xFFFFFFFF, my_crc, offset);
        int right_bytes = __shfl_down_sync(0xFFFFFFFF, my_bytes, offset);
        if ((lane_id & ((offset << 1) - 1)) == 0) {
            my_crc = crc24b_shift_bytes_fast(my_crc, right_bytes) ^ right_crc;
            my_bytes += right_bytes;
        }
    }

    if (lane_id == 0) {
        s_warp_crcs[warp_id] = my_crc;
        s_warp_bytes[warp_id] = my_bytes;
    }
    __syncthreads();

    constexpr int num_warps = 8;
    if (warp_id == 0 && lane_id < num_warps) {
        my_crc = s_warp_crcs[lane_id];
        my_bytes = s_warp_bytes[lane_id];

        #pragma unroll
        for (int offset = 1; offset < num_warps; offset <<= 1) {
            uint32_t right_crc = __shfl_down_sync(0xFF, my_crc, offset);
            int right_bytes = __shfl_down_sync(0xFF, my_bytes, offset);
            if ((lane_id & ((offset << 1) - 1)) == 0) {
                my_crc = crc24b_shift_bytes_fast(my_crc, right_bytes) ^ right_crc;
                my_bytes += right_bytes;
            }
        }
    }

    return (tid == 0) ? (my_crc & 0xFFFFFF) : 0;
}

// ============================================================================
// Transport Block Encoder Context
// ============================================================================

static constexpr size_t PDSCH_TB_SYMBOL_GRAPH_CACHE_LIMIT = 16;

struct tb_symbol_graph_key {
    const uint8_t* d_tb_input = nullptr;
    const uint32_t* d_tb_crc = nullptr;
    int8_t* d_symbols_int8 = nullptr;
    const uint32_t* d_re_offsets = nullptr;
    uint16_t* d_grid_bf16 = nullptr;
    cudaStream_t stream = nullptr;
    int symbol_offset = 0;
    int nof_re = 0;
    int nof_ports = 0;
    int nof_layers = 0;
    int nof_grid_re_per_port = 0;
    uint32_t weight_real_bits = 0;
    bool output_bf16_grid = false;
};

struct tb_symbol_graph_entry {
    tb_symbol_graph_key key;
    cudaGraph_t graph = nullptr;
    cudaGraphExec_t exec = nullptr;
    uint64_t use_counter = 0;
};

static bool operator==(const tb_symbol_graph_key& lhs, const tb_symbol_graph_key& rhs) {
    return lhs.d_tb_input == rhs.d_tb_input && lhs.d_tb_crc == rhs.d_tb_crc &&
           lhs.d_symbols_int8 == rhs.d_symbols_int8 && lhs.d_re_offsets == rhs.d_re_offsets &&
           lhs.d_grid_bf16 == rhs.d_grid_bf16 && lhs.stream == rhs.stream &&
           lhs.symbol_offset == rhs.symbol_offset && lhs.nof_re == rhs.nof_re &&
           lhs.nof_ports == rhs.nof_ports && lhs.nof_layers == rhs.nof_layers &&
           lhs.nof_grid_re_per_port == rhs.nof_grid_re_per_port &&
           lhs.weight_real_bits == rhs.weight_real_bits && lhs.output_bf16_grid == rhs.output_bf16_grid;
}

static uint32_t float_to_bits(float value) {
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

struct tb_encoder_ctx {
    tb_encoder_config_t config;
    nr_tb_config_t tb_cfg;

    ldpc_encoder_handle_t ldpc_enc;
    rate_matcher_handle_t rate_matcher;
    scrambler_handle_t scrambler;

    // Device buffers
    // TB + CRC
    uint8_t* d_tb_with_crc;
    // Segmented code blocks
    uint32_t* d_cb_bits;
    // LDPC encoded
    uint32_t* d_encoded_bits;
    // Rate matched output
    uint32_t* d_rate_matched;
    // Bit interleaved (before scrambling)
    uint32_t* d_interleaved;
    // Scrambled output
    uint32_t* d_scrambled;
    // Pre-allocated CRC buffer (avoids malloc in hot path)
    uint32_t* d_crc;
    // Scratch for multi-CTA TB CRC
    uint32_t* d_crc_chunk_crcs;
    // Scratch for multi-CTA TB CRC
    int* d_crc_chunk_sizes;

    // Secondary stream for parallel scrambler execution (Phase 2 optimization)
    cudaStream_t scrambler_stream;
    // Event to sync scrambler completion
    cudaEvent_t scrambler_done;

    // Required buffer sizes for current config
    size_t tb_with_crc_size;
    size_t cb_bits_size;
    size_t encoded_bits_size;
    size_t rate_matched_size;
    // Total output words
    size_t output_words;

    // Allocated buffer sizes (for reuse without malloc when size fits)
    size_t alloc_tb_with_crc_size;
    size_t alloc_cb_bits_size;
    size_t alloc_encoded_bits_size;
    size_t alloc_rate_matched_size;
    size_t alloc_output_words;
    int alloc_crc_chunks;

    // Per-CB rate matching (for variable CB lengths per 3GPP TS 38.212 Section 5.4.2.1)
    // Number of CBs with short E
    int nof_short_segments;
    // Rate-matched length for short CBs (floor)
    int E_short;
    // Rate-matched length for long CBs (ceil)
    int E_long;

    std::mutex graph_mutex;
    std::vector<tb_symbol_graph_entry> symbol_graphs;
    tb_symbol_graph_key pending_symbol_graph_key;
    bool pending_symbol_graph_key_valid;
    bool symbol_graph_capture_failed;
    uint64_t symbol_graph_use_counter;

    /// When true, configure must never cudaMalloc/cudaFree (resident RT lane mode).
    bool rt_locked = false;
};

static bool pdsch_cuda_graphs_enabled() {
    // Default OFF. Graph capture/instantiate is a host CUDA API tax: nsys under multi-cell
    // load shows cudaGraphInstantiate + BeginCapture as top API costs; OTA small grants
    // also thrash because graph keys include device buffer pointers + nof_re (PRB shape),
    // so RAR/control grants rarely replay a warm graph and often pay capture or the
    // two-hit miss path instead. Opt in with OCUDU_PDSCH_CUDA_GRAPHS=1 only for steady
    // full-buffer shapes that actually hit the cache.
    static const bool enabled = env_flag_enabled_default("OCUDU_PDSCH_CUDA_GRAPHS", false);
    return enabled;
}

static void destroy_tb_symbol_graph_entry(tb_symbol_graph_entry& entry) {
    if (entry.exec != nullptr) {
        cudaGraphExecDestroy(entry.exec);
        entry.exec = nullptr;
    }
    if (entry.graph != nullptr) {
        cudaGraphDestroy(entry.graph);
        entry.graph = nullptr;
    }
    entry.key = {};
    entry.use_counter = 0;
}

static void destroy_tb_symbol_graphs(tb_encoder_ctx* handle) {
    if (handle == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    for (auto& entry : handle->symbol_graphs) {
        destroy_tb_symbol_graph_entry(entry);
    }
    handle->symbol_graphs.clear();
    handle->pending_symbol_graph_key = {};
    handle->pending_symbol_graph_key_valid = false;
    handle->symbol_graph_capture_failed = false;
    handle->symbol_graph_use_counter = 0;
}

// ============================================================================
// Transport Block Decoder Context
// ============================================================================

__global__ void __launch_bounds__(256, 4) fused_tb_segment_crc_kernel(
    const uint8_t* __restrict__ d_tb_input,
    const uint32_t* __restrict__ d_tb_crc,
    uint32_t* __restrict__ d_cb_output,
    int tb_size_bits,
    int tb_crc_bits,
    int cb_size_bits,
    int cb_crc_bits,
    int num_cbs,
    int cb_stride_words,
    int num_filler_bits  // F - filler bits per CB from LDPC config
) {
    int cb_idx = blockIdx.x;
    if (cb_idx >= num_cbs) return;

    // Shared memory for TB CRC bytes (up to 3 bytes for CRC24)
    __shared__ uint8_t s_tb_crc[4];
    __shared__ uint32_t s_cb_crc_warp_crcs[8];
    __shared__ int s_cb_crc_warp_bytes[8];

    // Thread 0 loads TB CRC into shared memory
    if (threadIdx.x == 0) {
        uint32_t crc_val = *d_tb_crc;
        if (tb_crc_bits == 24) {
            s_tb_crc[0] = (crc_val >> 16) & 0xFF;
            s_tb_crc[1] = (crc_val >> 8) & 0xFF;
            s_tb_crc[2] = crc_val & 0xFF;
        } else {  // 16 bits
            s_tb_crc[0] = (crc_val >> 8) & 0xFF;
            s_tb_crc[1] = crc_val & 0xFF;
        }
    }
    __syncthreads();

    // Calculate this CB's portion of TB
    // Use LDPC-derived segment size (matches CPU segmenter behavior):
    // - K = cb_size_bits (total LDPC input bits = Kb * Z)
    // - K' = K - F (actual info bits per CB including CB CRC)
    // - cb_info_bits = K' - CB_CRC (data bits from TB per CB)
    //
    // For multi-CB last CB: cb_info_bits_last = cb_info_bits - TB_CRC (TB CRC handled separately)
    // For single-CB (cb_crc_bits == 0): include TB CRC in CB data (no subtraction)
    // Actual info bits per CB (incl CB CRC)
    int K_prime = cb_size_bits - num_filler_bits;
    // Data bits from TB per CB
    int cb_info_bits = K_prime - cb_crc_bits;

    // All CBs (including last) copy cb_info_bits of data
    // The data comes from the combined TB+TB_CRC stream
    int this_cb_data_bits = cb_info_bits;

    // Compute cb_start_bit by summing previous CBs' data bits
    int cb_start_bit = cb_idx * cb_info_bits;


    // Output pointer for this CB
    uint32_t* cb_ptr = d_cb_output + cb_idx * cb_stride_words;

    bool byte_aligned_fast_path = ((cb_start_bit | this_cb_data_bits | tb_size_bits | tb_crc_bits) & 7) == 0;

    // Phase 1: Segment TB data into this CB (parallel across threads).
    // Common PDSCH transport blocks are byte-aligned, so preserve byte order
    // directly instead of rebuilding every output word bit-by-bit.
    if (byte_aligned_fast_path) {
        int cb_start_byte = cb_start_bit >> 3;
        int data_bytes = this_cb_data_bits >> 3;
        int tb_bytes = tb_size_bits >> 3;

        for (int word_idx = threadIdx.x; word_idx < cb_stride_words; word_idx += blockDim.x) {
            int byte_base = word_idx << 2;
            uint32_t word = 0;

            #pragma unroll
            for (int byte = 0; byte < 4; ++byte) {
                int local_byte = byte_base + byte;
                uint8_t value = 0;

                if (local_byte < data_bytes) {
                    int tb_byte_idx = cb_start_byte + local_byte;
                    if (tb_byte_idx < tb_bytes) {
                        value = d_tb_input[tb_byte_idx];
                    } else if (tb_byte_idx < tb_bytes + (tb_crc_bits >> 3)) {
                        value = s_tb_crc[tb_byte_idx - tb_bytes];
                    }
                }

                word |= static_cast<uint32_t>(value) << (8 * byte);
            }

            cb_ptr[word_idx] = word;
        }
    } else {
        for (int word_idx = threadIdx.x; word_idx < cb_stride_words; word_idx += blockDim.x) {
            uint32_t word = 0;

            // Pack 32 bits into this word
            int base_bit = word_idx * 32;
            for (int b = 0; b < 32; b++) {
                int bit_idx = base_bit + b;
                // Past CB size = filler region
                if (bit_idx >= cb_size_bits) break;

                // Only copy data for data region (0 to this_cb_data_bits-1)
                // CB CRC goes at position this_cb_data_bits
                // Filler region after CB CRC stays 0
                if (bit_idx < this_cb_data_bits) {
                    int tb_bit_idx = cb_start_bit + bit_idx;
                    uint8_t bit_val = 0;

                    // Read from TB data or TB CRC depending on position
                    // TB CRC is distributed across CBs for both single-CB and multi-CB cases
                    if (tb_bit_idx < tb_size_bits) {
                        // Read from TB data
                        int byte_idx = tb_bit_idx / 8;
                        int bit_pos = tb_bit_idx % 8;
                        bit_val = (d_tb_input[byte_idx] >> (7 - bit_pos)) & 1;
                    } else if (tb_bit_idx < tb_size_bits + tb_crc_bits) {
                        // Read from TB CRC (bits after TB data, distributed across CBs)
                        int crc_bit_idx = tb_bit_idx - tb_size_bits;
                        // TB CRC is stored MSB-first in s_tb_crc (byte 0 = MSB)
                        int crc_byte_idx = crc_bit_idx / 8;
                        int crc_bit_pos = crc_bit_idx % 8;
                        bit_val = (s_tb_crc[crc_byte_idx] >> (7 - crc_bit_pos)) & 1;
                    }
                    // else: past TB+CRC = 0 (shouldn't happen for valid segmentation)

                    // MSB-first within each byte
                    int byte_in_word = b / 8;
                    int bit_in_byte = 7 - (b % 8);
                    int out_bit_pos = byte_in_word * 8 + bit_in_byte;
                    word |= (uint32_t)bit_val << out_bit_pos;
                }
                // CB CRC region and filler bits are 0 (implicit)
            }

            cb_ptr[word_idx] = word;
        }
    }

    // Sync before CB CRC computation
    __syncthreads();

    // Phase 2: Compute and attach CB CRC24B. All threads compute the
    // full-byte CRC region; thread 0 handles partial-byte tails and writes.
    if (cb_crc_bits > 0) {
        // Compute CRC over the data bits we actually copied (this_cb_data_bits)
        // CB CRC is placed at position this_cb_data_bits
        int info_bits = this_cb_data_bits;
        int info_bytes = info_bits / 8;

        // Compute CRC24B over info bits
        uint8_t* cb_bytes = (uint8_t*)cb_ptr;
        uint32_t crc = crc24b_update_bytes_parallel_block(cb_bytes, info_bytes, s_cb_crc_warp_crcs, s_cb_crc_warp_bytes);
        __syncthreads();

        int remainder_bits = info_bits % 8;
        if (threadIdx.x == 0) {
            if (remainder_bits != 0) {
                uint8_t byte_val = cb_bytes[info_bytes] & (0xFF << (8 - remainder_bits));
                uint8_t index = ((crc >> 16) ^ byte_val) & 0xFF;
                crc = ((crc << 8) ^ TB_CRC24B_TABLE[index]) & 0xFFFFFF;
            }

            // Handle non-byte-aligned input: reverse CRC bits
            // This compensates for the zero-padding of the partial last byte
            if (remainder_bits != 0) {
                int reverse_bits = 8 - remainder_bits;
                for (int m = 0; m < reverse_bits; m++) {
                    if (crc & 1) {
                        crc = (crc ^ CRC24B_POLY) >> 1;
                    } else {
                        crc = crc >> 1;
                    }
                }
                crc &= 0xFFFFFF;
            }

            // Store CRC24B at the end of info bits
            int crc_byte_start = info_bits / 8;
            int crc_bit_offset = info_bits % 8;

            if (crc_bit_offset == 0) {
                // CRC starts at byte boundary
                cb_bytes[crc_byte_start] = (crc >> 16) & 0xFF;
                cb_bytes[crc_byte_start + 1] = (crc >> 8) & 0xFF;
                cb_bytes[crc_byte_start + 2] = crc & 0xFF;
            } else {
                // CRC starts mid-byte (rare case)
                for (int i = 0; i < 24; i++) {
                    int bit_pos = info_bits + i;
                    int byte_idx_out = bit_pos / 8;
                    int bit_in_byte = 7 - (bit_pos % 8);
                    uint8_t crc_bit = (crc >> (23 - i)) & 1;
                    if (crc_bit) {
                        cb_bytes[byte_idx_out] |= (1 << bit_in_byte);
                    }
                }
            }
        }
    }
}

// ============================================================================
// FULLY-FUSED TB CRC + Segment Kernel (eliminates separate CRC kernel)
// ============================================================================

/// \brief De-segment code blocks back to transport block
__global__ void bits_to_bytes_kernel(
    const uint32_t* __restrict__ d_bits,
    uint8_t* __restrict__ d_bytes,
    int num_bytes
) {
    int idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (idx >= num_bytes) return;

    uint8_t byte = 0;
    for (int b = 0; b < 8; b++) {
        int bit_idx = idx * 8 + b;
        int word_idx = bit_idx / 32;
        int word_bit = bit_idx % 32;
        uint8_t bit = (d_bits[word_idx] >> word_bit) & 1;
        byte |= bit << (7 - b);
    }

    d_bytes[idx] = byte;
}

/// \brief Clear unused bits in the last byte of a buffer (for non-byte-aligned TBS)
#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
/// \brief Diagnostic kernel to print CB boundary values.
__global__ void pdsch_cb_boundary_diagnostics_kernel(
    const uint32_t* __restrict__ d_rate_matched,
    const uint32_t* __restrict__ d_scramble_seq,
    int nof_short,
    int E_short,
    int E_long,
    int words_per_cb,
    int Q_m,
    int total_bits
) {
    if (threadIdx.x != 0 || blockIdx.x != 0) return;

    // Print values around the CB boundary.
    int short_cb_total_bits = nof_short * E_short;
    printf("[GPU CB Boundary Diagnostics] short_cb_total_bits=%d, words_per_cb=%d\n",
           short_cb_total_bits,
           words_per_cb);

    for (int out_bit_idx = short_cb_total_bits - 5; out_bit_idx < short_cb_total_bits + 5 && out_bit_idx < total_bits; out_bit_idx++) {
        if (out_bit_idx < 0) continue;

        // Step 1: Find CB and bit position
        int cb_idx, bit_in_cb, bits_per_cb;
        if (out_bit_idx < short_cb_total_bits) {
            cb_idx = out_bit_idx / E_short;
            bit_in_cb = out_bit_idx % E_short;
            bits_per_cb = E_short;
        } else {
            int offset = out_bit_idx - short_cb_total_bits;
            cb_idx = nof_short + offset / E_long;
            bit_in_cb = offset % E_long;
            bits_per_cb = E_long;
        }

        // Interleaving
        int K = bits_per_cb / Q_m;
        int j = bit_in_cb / Q_m;
        int i = bit_in_cb % Q_m;
        int in_bit_in_cb = i * K + j;

        // Read from rate matched buffer (MSB-first)
        int in_word = cb_idx * words_per_cb + in_bit_in_cb / 32;
        int in_bit_in_word = in_bit_in_cb % 32;
        int in_byte_in_word = in_bit_in_word / 8;
        int in_bit_in_byte = 7 - (in_bit_in_word % 8);
        int in_bit_pos = in_byte_in_word * 8 + in_bit_in_byte;
        uint32_t rm_bit = (d_rate_matched[in_word] >> in_bit_pos) & 1u;

        // Scrambling bit (MSB-first to match gold_sequence_generate_kernel)
        int scr_word_idx = out_bit_idx / 32;
        // MSB-first: bit 0 at position 31
        int scr_bit_pos = 31 - (out_bit_idx % 32);
        uint32_t scr_bit = (d_scramble_seq[scr_word_idx] >> scr_bit_pos) & 1u;

        printf("  out[%d]: cb=%d, bit_in_cb=%d, K=%d, in_bit=%d, in_word=%d, rm=%d, scr=%d, final=%d\n",
               out_bit_idx, cb_idx, bit_in_cb, K, in_bit_in_cb, in_word, rm_bit, scr_bit, rm_bit ^ scr_bit);
    }
}
#endif

/// \brief FUSED kernel: interleave + scramble + pack_to_bytes in ONE pass!
///
/// This replaces 3 separate kernel launches with 1, eliminating ~30-40µs of
/// kernel launch overhead. Each thread processes 4 output bytes (32 bits = 1 word).
///
/// Input: d_rate_matched (per-CB word-aligned layout)
/// Output: d_output_bytes (packed scrambled interleaved bytes)
///
/// Supports variable per-CB E values per 3GPP TS 38.212 Section 5.4.2.1:
///   - CBs 0 to nof_short-1 have E_short bits
///   - CBs nof_short to num_cbs-1 have E_long bits
__global__ void interleave_scramble_pack_kernel(
    const uint32_t* __restrict__ d_rate_matched,  // Input: rate matched bits (per-CB layout)
    const uint32_t* __restrict__ d_scramble_seq,  // Scrambling sequence
    uint8_t* __restrict__ d_output_bytes,         // Output: packed bytes
    int nof_short,      // Number of CBs with E_short
    int E_short,        // Rate-matched length for short CBs
    int E_long,         // Rate-matched length for long CBs
    int words_per_cb,   // Words per CB in input (based on E_long for uniform stride)
    int num_cbs,
    int Q_m,            // Modulation order (for interleaving)
    int total_bits,     // Total output bits
    int num_bytes       // Total output bytes
) {
    // Each thread processes 4 bytes (32 bits) for better efficiency
    int word_idx = blockIdx.x * blockDim.x + threadIdx.x;
    int base_byte = word_idx * 4;
    if (base_byte >= num_bytes) return;

    // Precompute boundary between short and long CBs
    int short_cb_total_bits = nof_short * E_short;

    // Process 4 bytes (32 bits)
    uint8_t bytes[4] = {0, 0, 0, 0};

    for (int byte_in_word = 0; byte_in_word < 4 && (base_byte + byte_in_word) < num_bytes; byte_in_word++) {
        uint8_t byte = 0;
        int byte_idx = base_byte + byte_in_word;

        for (int b = 0; b < 8; b++) {
            int out_bit_idx = byte_idx * 8 + b;
            if (out_bit_idx >= total_bits) break;

            // Step 1: Find which CB and bit position (handling variable E per CB)
            int cb_idx;
            int bit_in_cb;
            int bits_per_cb;

            if (out_bit_idx < short_cb_total_bits) {
                // In the short CB region
                cb_idx = out_bit_idx / E_short;
                bit_in_cb = out_bit_idx % E_short;
                bits_per_cb = E_short;
            } else {
                // In the long CB region
                int offset = out_bit_idx - short_cb_total_bits;
                cb_idx = nof_short + offset / E_long;
                bit_in_cb = offset % E_long;
                bits_per_cb = E_long;
            }

            // Apply bit interleaving per 3GPP TS 38.212 Section 5.4.2.2
            // Number of symbols for this CB
            int K = bits_per_cb / Q_m;
            int j = bit_in_cb / Q_m;
            int i = bit_in_cb % Q_m;
            int in_bit_in_cb = i * K + j;

            // Read from rate matched buffer (MSB-first within each byte)
            int in_word = cb_idx * words_per_cb + in_bit_in_cb / 32;
            int in_bit_in_word = in_bit_in_cb % 32;
            int in_byte_in_word = in_bit_in_word / 8;
            // MSB-first within byte
            int in_bit_in_byte = 7 - (in_bit_in_word % 8);
            int in_bit_pos = in_byte_in_word * 8 + in_bit_in_byte;
            uint32_t bit = (d_rate_matched[in_word] >> in_bit_pos) & 1u;

            // Step 2: Apply scrambling based on OUTPUT position (after interleaving)
            // Per 3GPP, scrambling is applied AFTER bit interleaving.
            // The scrambling sequence is continuous across all CBs.
            // Read scrambling bit (MSB-first to match gold_sequence_generate_kernel)
            int scr_word_idx = out_bit_idx / 32;
            // MSB-first: bit 0 at position 31
            int scr_bit_pos = 31 - (out_bit_idx % 32);
            uint32_t scr_bit = (d_scramble_seq[scr_word_idx] >> scr_bit_pos) & 1u;
            bit ^= scr_bit;

            // Step 3: Pack into output byte
            // Use same bit ordering as fallback path (interleave_and_compact + bits_to_bytes)
            // which produces: output bit i at byte bit (7 - i%8) in the intermediate word,
            // then bits_to_bytes reads word bit j and puts at byte bit (7-j%8).
            // Net effect: output bit i → byte bit (i%8) (LSB-first within byte)
            byte |= (uint8_t)bit << b;

#ifdef OCUDU_PHY_CUDA_PDSCH_BIT_DIAGNOSTICS
            // Diagnostics: trace specific bit positions around symbol 104 for QPSK.
            if (out_bit_idx >= 208 && out_bit_idx <= 215) {
                printf("[GPU BIT DIAG] out_bit[%d]: cb=%d, bit_in_cb=%d, K=%d, j=%d, i=%d, in_bit=%d | "
                       "rm_bit=%d (word %d, pos %d), scr_bit=%d, final=%d, byte_in_word=%d, b=%d, byte_pos=%d\n",
                       out_bit_idx, cb_idx, bit_in_cb, K, j, i, in_bit_in_cb,
                       (d_rate_matched[in_word] >> in_bit_pos) & 1u, in_word, in_bit_pos,
                       scr_bit, bit, byte_in_word, b, 7 - b);
            }
#endif
        }
        bytes[byte_in_word] = byte;
    }

    // Write output bytes
    for (int i = 0; i < 4 && (base_byte + i) < num_bytes; i++) {
        d_output_bytes[base_byte + i] = bytes[i];
    }
}

/// \brief Compact per-CB word-aligned bits into a continuous stream
///
/// Takes bits from multiple CBs with word-aligned storage and packs them
/// into a continuous bit stream.
///
/// Supports variable per-CB E values per 3GPP TS 38.212 Section 5.4.2.1:
///   - CBs 0 to nof_short-1 have E_short bits
///   - CBs nof_short to num_cbs-1 have E_long bits
///
/// Input layout:
///   CB 0: words_per_cb words (bits 0 to E_short/E_long-1 valid)
///   CB 1: words_per_cb words (bits 0 to E_short/E_long-1 valid)
///   ...
///
/// Output layout:
///   Continuous bit stream: CB0[0..E0-1], CB1[0..E1-1], ...
__global__ void compact_cb_bits_kernel(
    const uint32_t* __restrict__ d_input,
    uint32_t* __restrict__ d_output,
    int nof_short,      // Number of CBs with E_short
    int E_short,        // Rate-matched length for short CBs
    int E_long,         // Rate-matched length for long CBs
    int words_per_cb,   // Words per CB in input (includes padding)
    int num_cbs,
    int total_bits      // Total output bits
) {
    int out_bit_idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (out_bit_idx >= total_bits) return;

    // Precompute boundary between short and long CBs
    int short_cb_total_bits = nof_short * E_short;

    // Find which CB and bit position (handling variable E per CB)
    int cb_idx;
    int bit_in_cb;

    if (out_bit_idx < short_cb_total_bits) {
        // In the short CB region
        cb_idx = out_bit_idx / E_short;
        bit_in_cb = out_bit_idx % E_short;
    } else {
        // In the long CB region
        int offset = out_bit_idx - short_cb_total_bits;
        cb_idx = nof_short + offset / E_long;
        bit_in_cb = offset % E_long;
    }

    if (cb_idx >= num_cbs) return;

    // Read from input (word-aligned per CB, MSB-first within each byte)
    int in_word = cb_idx * words_per_cb + bit_in_cb / 32;
    int in_bit_in_word = bit_in_cb % 32;
    int in_byte_in_word = in_bit_in_word / 8;
    // MSB-first within byte
    int in_bit_in_byte = 7 - (in_bit_in_word % 8);
    int in_bit = in_byte_in_word * 8 + in_bit_in_byte;
    uint32_t bit = (d_input[in_word] >> in_bit) & 1u;

    // Write to output (continuous stream, MSB-first within each byte)
    int out_word = out_bit_idx / 32;
    int out_bit_in_word = out_bit_idx % 32;
    int out_byte_in_word = out_bit_in_word / 8;
    // MSB-first within byte
    int out_bit_in_byte = 7 - (out_bit_in_word % 8);
    int out_bit = out_byte_in_word * 8 + out_bit_in_byte;
    atomicOr(&d_output[out_word], bit << out_bit);
}

/// \brief Interleave and compact per-CB bits in one pass
///
/// Per 3GPP TS 38.212 Section 5.4.2.2:
///   e(j*Qm + i) = f(i*K + j)  for i=0..Qm-1, j=0..K-1
/// where K = E/Qm (number of symbols per CB).
///
/// This kernel reads from per-CB word-aligned rate-matched data,
/// applies the interleaving formula per CB, and writes to a
/// continuous output stream (all CBs concatenated without padding).
///
/// Supports variable per-CB E values per 3GPP TS 38.212 Section 5.4.2.1:
///   - CBs 0 to nof_short-1 have E_short bits
///   - CBs nof_short to num_cbs-1 have E_long bits
__global__ void interleave_and_compact_kernel(
    const uint32_t* __restrict__ d_input,
    uint32_t* __restrict__ d_output,
    int nof_short,      // Number of CBs with E_short
    int E_short,        // Rate-matched length for short CBs
    int E_long,         // Rate-matched length for long CBs
    int words_per_cb,   // Words per CB in input (includes padding)
    int num_cbs,
    int Q_m,            // Modulation order
    int total_bits      // Total output bits
) {
    int out_bit_idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (out_bit_idx >= total_bits) return;

    // Precompute boundary between short and long CBs
    int short_cb_total_bits = nof_short * E_short;

    // Find which CB and bit position (handling variable E per CB)
    int cb_idx;
    int bit_in_cb;
    int bits_per_cb;

    if (out_bit_idx < short_cb_total_bits) {
        // In the short CB region
        cb_idx = out_bit_idx / E_short;
        bit_in_cb = out_bit_idx % E_short;
        bits_per_cb = E_short;
    } else {
        // In the long CB region
        int offset = out_bit_idx - short_cb_total_bits;
        cb_idx = nof_short + offset / E_long;
        bit_in_cb = offset % E_long;
        bits_per_cb = E_long;
    }

    if (cb_idx >= num_cbs) return;

    // Per 3GPP TS 38.212 Section 5.4.2.2:
    // Output position j*Qm + i reads from input position i*K + j
    // Number of symbols per CB
    int K = bits_per_cb / Q_m;
    // Symbol index
    int j = bit_in_cb / Q_m;
    // Bit index within symbol
    int i = bit_in_cb % Q_m;
    // Input position within CB
    int in_bit_in_cb = i * K + j;

    // Read from input (word-aligned per CB, MSB-first within each byte)
    int in_word = cb_idx * words_per_cb + in_bit_in_cb / 32;
    int in_bit_in_word = in_bit_in_cb % 32;
    int in_byte_in_word = in_bit_in_word / 8;
    // MSB-first within byte
    int in_bit_in_byte = 7 - (in_bit_in_word % 8);
    int in_bit = in_byte_in_word * 8 + in_bit_in_byte;
    uint32_t bit = (d_input[in_word] >> in_bit) & 1u;

    // Write to output (continuous stream, MSB-first within each byte)
    int out_word = out_bit_idx / 32;
    int out_bit_in_word = out_bit_idx % 32;
    int out_byte_in_word = out_bit_in_word / 8;
    // MSB-first within byte
    int out_bit_in_byte = 7 - (out_bit_in_word % 8);
    int out_bit = out_byte_in_word * 8 + out_bit_in_byte;
    atomicOr(&d_output[out_word], bit << out_bit);
}

/// \brief Clear unused bits in the last data byte when TBS is not byte-aligned
///
/// For CRC correctness, unused bits must be zeros (not garbage from input).
/// CRC is computed over rounded-up bytes, so bits beyond TBS affect the CRC value.


// Maximum sizes for pre-allocation (avoids any runtime cudaMalloc/cudaFree)
// Based on the maximum NR TBS and coded-bit allocation supported by this backend:
// - Max TBS: NR_MAX_TBS_BITS (~1.28Mbits); reserve 200KB with CRC and headroom
// - Max CBs: ceil((A + TB CRC) / (K_cb - CB CRC)) for BG1
// - Max LDPC input: Kb=22 * Z=384 = 8448 bits/CB = 264 words/CB
// - Max LDPC output: 66 * Z = 25344 bits/CB = 792 words/CB
// - Max rate matched: G up to 2Mbits plus per-CB word-rounding slack
    static constexpr size_t MAX_TB_WITH_CRC_BYTES = 200000;
    // 16 KiB slices keep each 256-thread block at ~64 bytes/thread while the serial GF-combine
    // stays cheap (<=13 chunks for the largest TB).
    static constexpr int PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES = 16384;
    static constexpr int MAX_CRC24A_CHUNKS =
        (MAX_TB_WITH_CRC_BYTES + PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES - 1) /
        PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES;
    static constexpr size_t MAX_PDSCH_CODEBLOCKS =
        (NR_MAX_TBS_BITS + NR_TB_CRC24A_BITS + (NR_LDPC_MAX_CB_INFO_BITS - NR_CB_CRC24B_BITS) - 1) /
        (NR_LDPC_MAX_CB_INFO_BITS - NR_CB_CRC24B_BITS);
    // ~256KB (2M bits / 32)
    static constexpr size_t MAX_OUTPUT_WORDS      = 65536;
    static constexpr size_t MAX_CB_BITS_SIZE      = MAX_PDSCH_CODEBLOCKS * 264 * sizeof(uint32_t);
    static constexpr size_t MAX_ENCODED_BITS_SIZE = MAX_PDSCH_CODEBLOCKS * 792 * sizeof(uint32_t);
    static constexpr size_t MAX_RATE_MATCHED_SIZE =
        (MAX_OUTPUT_WORDS + MAX_PDSCH_CODEBLOCKS) * sizeof(uint32_t);

nr_ldpc_status_t tb_encoder_create(tb_encoder_handle_t* handle) {
    if (!handle) return NR_LDPC_ERROR_INVALID_CONFIG;

    tb_encoder_ctx* ctx = new (std::nothrow) tb_encoder_ctx();
    if (!ctx) return NR_LDPC_ERROR_ALLOC_FAILED;

    // Create sub-components
    nr_ldpc_status_t status = ldpc_encoder_create(&ctx->ldpc_enc);
    if (status != NR_LDPC_SUCCESS) {
        delete ctx;
        return status;
    }

    status = rate_matcher_create(&ctx->rate_matcher);
    if (status != NR_LDPC_SUCCESS) {
        ldpc_encoder_destroy(ctx->ldpc_enc);
        delete ctx;
        return status;
    }

    status = scrambler_create(&ctx->scrambler);
    if (status != NR_LDPC_SUCCESS) {
        rate_matcher_destroy(ctx->rate_matcher);
        ldpc_encoder_destroy(ctx->ldpc_enc);
        delete ctx;
        return status;
    }

    // Pre-allocate CRC buffer (avoids malloc/free in hot encode path)
    cudaError_t err = cudaMalloc(&ctx->d_crc, sizeof(uint32_t));
    if (err != cudaSuccess) {
        scrambler_destroy(ctx->scrambler);
        rate_matcher_destroy(ctx->rate_matcher);
        ldpc_encoder_destroy(ctx->ldpc_enc);
        delete ctx;
        return NR_LDPC_ERROR_ALLOC_FAILED;
    }

    err = cudaMalloc(&ctx->d_crc_chunk_crcs, MAX_CRC24A_CHUNKS * sizeof(uint32_t));
    if (err != cudaSuccess) goto alloc_failed;
    err = cudaMalloc(&ctx->d_crc_chunk_sizes, MAX_CRC24A_CHUNKS * sizeof(int));
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_crc_chunks = MAX_CRC24A_CHUNKS;

    // PRE-ALLOCATE ALL BUFFERS TO MAX SIZE
    // Avoid cudaMalloc/cudaFree in the slot hot path.
    err = cudaMalloc(&ctx->d_tb_with_crc, MAX_TB_WITH_CRC_BYTES);
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_tb_with_crc_size = MAX_TB_WITH_CRC_BYTES;

    err = cudaMalloc(&ctx->d_cb_bits, MAX_CB_BITS_SIZE);
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_cb_bits_size = MAX_CB_BITS_SIZE;

    err = cudaMalloc(&ctx->d_encoded_bits, MAX_ENCODED_BITS_SIZE);
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_encoded_bits_size = MAX_ENCODED_BITS_SIZE;

    err = cudaMalloc(&ctx->d_rate_matched, MAX_RATE_MATCHED_SIZE);
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_rate_matched_size = MAX_RATE_MATCHED_SIZE;

    err = cudaMalloc(&ctx->d_interleaved, MAX_OUTPUT_WORDS * sizeof(uint32_t));
    if (err != cudaSuccess) goto alloc_failed;

    err = cudaMalloc(&ctx->d_scrambled, MAX_OUTPUT_WORDS * sizeof(uint32_t));
    if (err != cudaSuccess) goto alloc_failed;
    ctx->alloc_output_words = MAX_OUTPUT_WORDS;

    // Create secondary stream and event for parallel scrambler execution (Phase 2 optimization)
    err = cudaStreamCreate(&ctx->scrambler_stream);
    if (err != cudaSuccess) goto alloc_failed;

    err = cudaEventCreateWithFlags(&ctx->scrambler_done, cudaEventDisableTiming);
    if (err != cudaSuccess) {
        cudaStreamDestroy(ctx->scrambler_stream);
        goto alloc_failed;
    }

    *handle = ctx;
    return NR_LDPC_SUCCESS;

alloc_failed:
    // Clean up on allocation failure
    if (ctx->d_scrambled) cudaFree(ctx->d_scrambled);
    if (ctx->d_interleaved) cudaFree(ctx->d_interleaved);
    if (ctx->d_rate_matched) cudaFree(ctx->d_rate_matched);
    if (ctx->d_encoded_bits) cudaFree(ctx->d_encoded_bits);
    if (ctx->d_cb_bits) cudaFree(ctx->d_cb_bits);
    if (ctx->d_tb_with_crc) cudaFree(ctx->d_tb_with_crc);
    if (ctx->d_crc_chunk_sizes) cudaFree(ctx->d_crc_chunk_sizes);
    if (ctx->d_crc_chunk_crcs) cudaFree(ctx->d_crc_chunk_crcs);
    if (ctx->d_crc) cudaFree(ctx->d_crc);
    scrambler_destroy(ctx->scrambler);
    rate_matcher_destroy(ctx->rate_matcher);
    ldpc_encoder_destroy(ctx->ldpc_enc);
    delete ctx;
    return NR_LDPC_ERROR_ALLOC_FAILED;
}

void tb_encoder_destroy(tb_encoder_handle_t handle) {
    if (!handle) return;

    destroy_tb_symbol_graphs(handle);

    ldpc_encoder_destroy(handle->ldpc_enc);
    rate_matcher_destroy(handle->rate_matcher);
    scrambler_destroy(handle->scrambler);

    // Destroy parallel scrambler stream and event
    if (handle->scrambler_done) cudaEventDestroy(handle->scrambler_done);
    if (handle->scrambler_stream) cudaStreamDestroy(handle->scrambler_stream);

    if (handle->d_tb_with_crc) cudaFree(handle->d_tb_with_crc);
    if (handle->d_cb_bits) cudaFree(handle->d_cb_bits);
    if (handle->d_encoded_bits) cudaFree(handle->d_encoded_bits);
    if (handle->d_rate_matched) cudaFree(handle->d_rate_matched);
    if (handle->d_interleaved) cudaFree(handle->d_interleaved);
    if (handle->d_scrambled) cudaFree(handle->d_scrambled);
    if (handle->d_crc_chunk_sizes) cudaFree(handle->d_crc_chunk_sizes);
    if (handle->d_crc_chunk_crcs) cudaFree(handle->d_crc_chunk_crcs);
    if (handle->d_crc) cudaFree(handle->d_crc);

    delete handle;
}

nr_ldpc_status_t tb_encoder_reconfigure_scrambling(tb_encoder_handle_t handle,
                                                   uint16_t            n_RNTI,
                                                   uint16_t            n_ID,
                                                   uint8_t             q)
{
    if (!handle) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (!handle->config.enable_scrambling || handle->scrambler == nullptr) {
        handle->config.n_RNTI = n_RNTI;
        handle->config.n_ID   = n_ID;
        handle->config.q      = q;
        return NR_LDPC_SUCCESS;
    }
    if (handle->config.n_RNTI == n_RNTI && handle->config.n_ID == n_ID && handle->config.q == q) {
        return NR_LDPC_SUCCESS;
    }

    nr_scrambling_config_t scr_cfg = {};
    scr_cfg.n_RNTI                 = n_RNTI;
    scr_cfg.n_ID                   = n_ID;
    scr_cfg.q                      = q;
    nr_ldpc_status_t status        = scrambler_configure(handle->scrambler, &scr_cfg);
    if (status != NR_LDPC_SUCCESS) {
        return status;
    }
    handle->config.n_RNTI = n_RNTI;
    handle->config.n_ID   = n_ID;
    handle->config.q      = q;
    return NR_LDPC_SUCCESS;
}

nr_ldpc_status_t tb_encoder_configure(tb_encoder_handle_t handle,
                                      const tb_encoder_config_t* cfg) {
    if (!handle || !cfg) return NR_LDPC_ERROR_INVALID_CONFIG;

    destroy_tb_symbol_graphs(handle);

    handle->config = *cfg;

    // Initialize TB configuration
    nr_ldpc_status_t status = nr_tb_init_config(&handle->tb_cfg, cfg->tb_size_bits, cfg->code_rate);
    if (status != NR_LDPC_SUCCESS) return status;

    // Override LDPC and segmentation parameters when provided by the CPU segmenter.
    // This keeps the GPU TB path aligned with the exact BG/Z/F/C shape used by
    // the CPU reference path.
    if (cfg->base_graph > 0) {
        handle->tb_cfg.ldpc_cfg.base_graph = cfg->base_graph;
    }
    if (cfg->num_code_blocks > 0) {
        handle->tb_cfg.num_code_blocks = cfg->num_code_blocks;
        handle->tb_cfg.cb_crc_bits = (cfg->num_code_blocks > 1) ? NR_CB_CRC24B_BITS : 0;
    }
    if (cfg->lifting_size > 0 || cfg->nof_filler_bits > 0) {
        nr_ldpc_config_t* ldpc_cfg = &handle->tb_cfg.ldpc_cfg;
        int old_Z = ldpc_cfg->lifting_size;
        int new_Z = (cfg->lifting_size > 0) ? cfg->lifting_size : old_Z;

        if (old_Z != new_Z || cfg->nof_filler_bits > 0 || cfg->base_graph > 0) {
            ldpc_cfg->lifting_size = new_Z;
            ldpc_cfg->lifting_set_index = nr_ldpc_get_lifting_set_index(new_Z);

            int Kb_full = (ldpc_cfg->base_graph == 1) ? NR_LDPC_BG1_INFO_NODES : NR_LDPC_BG2_INFO_NODES;
            int K_prime = Kb_full * new_Z;
            ldpc_cfg->num_filler_bits = (cfg->nof_filler_bits > 0) ? cfg->nof_filler_bits : ldpc_cfg->num_filler_bits;
            ldpc_cfg->num_info_bits = K_prime - ldpc_cfg->num_filler_bits;
            handle->tb_cfg.cb_size_bits = ldpc_cfg->num_info_bits;
            handle->tb_cfg.filler_bits = ldpc_cfg->num_filler_bits;

            int N = (ldpc_cfg->base_graph == 1) ?
                    NR_LDPC_BG1_UNPUNCTURED_VARS * new_Z :
                    NR_LDPC_BG2_UNPUNCTURED_VARS * new_Z;
            ldpc_cfg->num_codeword_bits = N;
            ldpc_cfg->num_parity_bits = N - K_prime;
            ldpc_cfg->max_parity_nodes = (ldpc_cfg->base_graph == 1) ?
                                          NR_LDPC_BG1_PARITY_NODES : NR_LDPC_BG2_PARITY_NODES;

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
            printf("[TB Encoder] LDPC override: BG=%d, Z=%d -> %d, K=%d, K'=%d, F=%d, C=%d, N=%d\n",
                   ldpc_cfg->base_graph, old_Z, new_Z, ldpc_cfg->num_info_bits, K_prime,
                   ldpc_cfg->num_filler_bits, handle->tb_cfg.num_code_blocks, N);
#endif
        }
    }

    // Configure LDPC encoder (fast encoder)
    status = ldpc_encoder_configure(handle->ldpc_enc, &handle->tb_cfg.ldpc_cfg);

    // Calculate per-CB rate-matched lengths per 3GPP TS 38.212 Section 5.4.2.1
    // Use CPU-provided values if available for multi-CB consistency
    if (cfg->E_short > 0 && cfg->E_long > 0) {
        // Use values from CPU segmenter for exact consistency
        handle->nof_short_segments = cfg->nof_short_segments;
        handle->E_short = cfg->E_short;
        handle->E_long = cfg->E_long;
    } else {
        // Compute internally (fallback for standalone use)
        int G = cfg->num_allocated_res;
        int Q_m = cfg->modulation_order;
        int nof_layers = cfg->num_layers;
        int C = handle->tb_cfg.num_code_blocks;
        int total_symbols = G / Q_m;
        int symbols_per_layer = total_symbols / nof_layers;

        // nof_short_segments = C - (symbols_per_layer % C)
        // Short CBs use floor, remaining use ceiling
        handle->nof_short_segments = C - (symbols_per_layer % C);
        int symbols_short = symbols_per_layer / C;
        // ceiling
        int symbols_long = (symbols_per_layer + C - 1) / C;
        handle->E_short = symbols_short * nof_layers * Q_m;
        handle->E_long = symbols_long * nof_layers * Q_m;
    }

    // Configure rate matcher with the longer E (all CBs must fit in this buffer)
    // We'll handle variable lengths in rate matching and interleaving
    nr_rate_match_config_t rm_cfg = {
        .E = handle->E_long,  // Use max E for buffer sizing
        .Q_m = cfg->modulation_order,
        .rv = cfg->redundancy_version,
        .N_cb = 0,  // Will be set automatically
        .k0 = 0,
        .limited_buffer = false
    };
    status = rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg);
    if (status != NR_LDPC_SUCCESS) return status;

    // Configure scrambler (if enabled)
    if (cfg->enable_scrambling) {
        nr_scrambling_config_t scr_cfg = {
            .n_RNTI = cfg->n_RNTI,
            .n_ID = cfg->n_ID,
            .q = cfg->q
        };
        status = scrambler_configure(handle->scrambler, &scr_cfg);
        if (status != NR_LDPC_SUCCESS) return status;
    }

    // Validate sizes fit the max preallocation from tb_encoder_create(). Never grow here —
    // resident RT lanes must not cudaMalloc on the slot path.
    int tb_crc_bits       = handle->tb_cfg.tb_crc_bits;
    int tb_with_crc_bytes = (cfg->tb_size_bits + tb_crc_bits + 7) / 8;

    int ldpc_input_bits    = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words           = (ldpc_input_bits + 31) / 32;
    int encoded_words      = ldpc_encoder_get_output_words(handle->ldpc_enc);
    int rm_words           = (rm_cfg.E + 31) / 32;
    int total_output_words = (cfg->num_allocated_res + 31) / 32;

    handle->tb_with_crc_size  = tb_with_crc_bytes;
    handle->cb_bits_size      = handle->tb_cfg.num_code_blocks * cb_words * sizeof(uint32_t);
    handle->encoded_bits_size = handle->tb_cfg.num_code_blocks * encoded_words * sizeof(uint32_t);
    handle->rate_matched_size = handle->tb_cfg.num_code_blocks * rm_words * sizeof(uint32_t);
    handle->output_words      = total_output_words;
    int required_crc_chunks =
        (static_cast<int>((cfg->tb_size_bits + 7) / 8) + PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES - 1) /
        PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES;

    if (static_cast<size_t>(handle->tb_with_crc_size) > handle->alloc_tb_with_crc_size ||
        required_crc_chunks > handle->alloc_crc_chunks ||
        handle->cb_bits_size > handle->alloc_cb_bits_size ||
        handle->encoded_bits_size > handle->alloc_encoded_bits_size ||
        handle->rate_matched_size > handle->alloc_rate_matched_size ||
        static_cast<size_t>(total_output_words) > handle->alloc_output_words) {
        // Shape exceeds max preallocation (or create() did not finish). Never grow in RT.
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    return NR_LDPC_SUCCESS;
}

void tb_encoder_lock_rt(tb_encoder_handle_t handle)
{
    if (handle != nullptr) {
        handle->rt_locked = true;
    }
}

nr_ldpc_status_t tb_encoder_encode(tb_encoder_handle_t handle,
                                   const uint8_t* d_tb_input,
                                   uint8_t* d_output,
                                   cudaStream_t stream) {
    if (!handle || !d_tb_input || !d_output) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    // Launch the scrambling sequence early because it is independent of TB data
    // and LDPC output. The main stream waits on it immediately before use.

    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;
    int total_bits = handle->config.num_allocated_res;
    int Q_m = handle->config.modulation_order;

    // Initialize CB CRC24B table (once, on first use)
    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    // =========================================================================
    // PARALLEL SCRAMBLER: Start sequence generation early on separate stream
    // =========================================================================
    // The scrambler sequence only depends on c_init (configured at scrambler_configure),
    // not on the actual TB data or LDPC output. We can generate it in parallel with
    // TB CRC, segmentation, and LDPC encoding.
    const uint32_t* d_scramble_seq = nullptr;
    bool scrambler_launched = false;
    if (handle->config.enable_scrambling && Q_m >= 2) {
        // Launch scrambler on secondary stream - will run in parallel with main pipeline
        nr_ldpc_status_t scr_status = scrambler_generate_sequence(
            handle->scrambler, total_bits, handle->scrambler_stream);
        if (scr_status == NR_LDPC_SUCCESS) {
            d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);
            scrambler_launched = true;
            // Record event when scrambler completes
            cudaEventRecord(handle->scrambler_done, handle->scrambler_stream);
        }
    }

    // =========================================================================
    // Step 1: Compute TB CRC separately (more reliable than fused kernel)
    // Step 2: Segment TB + attach CB CRC
    // =========================================================================
    // Compute TB CRC
    if (handle->tb_cfg.tb_crc_bits == 24) {
        crc24a_compute(d_tb_input, handle->config.tb_size_bits, handle->d_crc, stream);
    } else {
        crc16_compute(d_tb_input, handle->config.tb_size_bits, (uint16_t*)handle->d_crc, stream);
    }

    // Initialize CB CRC table if needed
    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    // Segment TB + attach CRCs
    fused_tb_segment_crc_kernel<<<handle->tb_cfg.num_code_blocks, 256, 0, stream>>>(
        d_tb_input,
        handle->d_crc,
        handle->d_cb_bits,
        handle->config.tb_size_bits,
        handle->tb_cfg.tb_crc_bits,
        ldpc_input_bits,  // K = Kb * Z (LDPC block size)
        handle->tb_cfg.cb_crc_bits,
        handle->tb_cfg.num_code_blocks,
        cb_words,
        handle->tb_cfg.ldpc_cfg.num_filler_bits);

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
    {
        cudaStreamSynchronize(stream);
        uint32_t h_crc = 0;
        cudaMemcpy(&h_crc, handle->d_crc, sizeof(uint32_t), cudaMemcpyDeviceToHost);
        fprintf(stderr, "[GPU PDSCH] TB CRC = 0x%06x (separate compute)\n", h_crc & 0x00FFFFFF);

        std::vector<uint32_t> cb_raw(cb_words * handle->tb_cfg.num_code_blocks);
        cudaMemcpy(cb_raw.data(), handle->d_cb_bits, cb_raw.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost);
        for (int cb = 0; cb < handle->tb_cfg.num_code_blocks; cb++) {
            fprintf(stderr, "[GPU PDSCH] CB%d data (K*Z=%d bits): first 32 bytes = ", cb, ldpc_input_bits);
            uint8_t* byte_ptr = (uint8_t*)(cb_raw.data() + cb * cb_words);
            for (int b = 0; b < 32; b++) {
                fprintf(stderr, "%02x ", byte_ptr[b]);
            }
            fprintf(stderr, "\n");

            // Print CRC region (TB ends at tb_size_bits, CRC is next 24 bits)
            int crc_byte_start = handle->config.tb_size_bits / 8;
            fprintf(stderr, "[GPU PDSCH] CB%d CRC region (bytes %d-%d): ", cb, crc_byte_start, crc_byte_start + 3);
            for (int b = crc_byte_start; b < crc_byte_start + 4 && b < cb_words * 4; b++) {
                fprintf(stderr, "%02x ", byte_ptr[b]);
            }
            fprintf(stderr, " (expected: %02x %02x %02x)\n",
                    (h_crc >> 16) & 0xFF, (h_crc >> 8) & 0xFF, h_crc & 0xFF);
        }
    }
#endif

    // Step 3: LDPC encoding.
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);
    ldpc_encoder_encode_batch(handle->ldpc_enc,
                                   handle->d_cb_bits, handle->d_encoded_bits,
                                   handle->tb_cfg.num_code_blocks, stream);

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
    // Diagnostics: print first few LDPC encoded bytes per CB before rate matching.
    {
        cudaStreamSynchronize(stream);
        std::vector<uint32_t> enc_diagnostics(handle->tb_cfg.num_code_blocks * encoded_words);
        cudaMemcpy(enc_diagnostics.data(), handle->d_encoded_bits, enc_diagnostics.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost);
        for (int cb = 0; cb < handle->tb_cfg.num_code_blocks; cb++) {
            fprintf(stderr, "[GPU PDSCH] CB%d LDPC encoded (N=%d words): first 8 bytes = ", cb, encoded_words);
            uint8_t* byte_ptr = (uint8_t*)(enc_diagnostics.data() + cb * encoded_words);
            for (int b = 0; b < 8; b++) {
                fprintf(stderr, "%02x ", byte_ptr[b]);
            }
            fprintf(stderr, "\n");
        }
    }
#endif

    // Step 4: Rate matching with per-CB E values (3GPP TS 38.212 Section 5.4.2.1)
    // Short CBs get E_short, long CBs get E_long
    int num_cbs = handle->tb_cfg.num_code_blocks;
    int nof_short = handle->nof_short_segments;
    int E_short = handle->E_short;
    int E_long = handle->E_long;
    // Uniform stride based on max E
    int rm_words = (E_long + 31) / 32;

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
    fprintf(stderr, "[GPU PDSCH] RM: num_cbs=%d, nof_short=%d, E_short=%d, E_long=%d, rm_words=%d\n",
            num_cbs, nof_short, E_short, E_long, rm_words);
#endif

    // Clear output buffer (needed when E_short < E_long)
    cudaMemsetAsync(handle->d_rate_matched, 0,
                    num_cbs * rm_words * sizeof(uint32_t), stream);

    if (nof_short == num_cbs) {
        // All CBs are short - configure with E_short and single batch call
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        // Note: for all-short case, E_words == rm_words, so use standard batch call
        rate_matcher_match_batch(handle->rate_matcher,
                                 handle->d_encoded_bits,
                                 handle->d_rate_matched,
                                 num_cbs,
                                 stream);
    } else if (nof_short == 0) {
        // All CBs are long - already configured with E_long, single batch call
        rate_matcher_match_batch(handle->rate_matcher,
                                 handle->d_encoded_bits,
                                 handle->d_rate_matched,
                                 num_cbs,
                                 stream);
    } else {
        // Mixed: rate match short CBs first, then long CBs
        // IMPORTANT: Use rm_words stride for uniform buffer layout
        // Configure for short CBs
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits,
                                         handle->d_rate_matched,
                                         nof_short,
                                         rm_words,  // Use uniform stride for short CBs
                                         stream);

        // Configure for long CBs
        nr_rate_match_config_t rm_cfg_long = {
            .E = E_long,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_long);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits + nof_short * encoded_words,
                                         handle->d_rate_matched + nof_short * rm_words,
                                         num_cbs - nof_short,
                                         rm_words,  // Use uniform stride for long CBs
                                         stream);
    }

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
    // Diagnostics: print first few rate-matched bits per CB.
    {
        cudaStreamSynchronize(stream);
        std::vector<uint32_t> rm_diagnostics(num_cbs * rm_words);
        cudaMemcpy(rm_diagnostics.data(), handle->d_rate_matched, rm_diagnostics.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost);
        for (int cb = 0; cb < num_cbs; cb++) {
            int E_cb = (cb < nof_short) ? E_short : E_long;
            fprintf(stderr, "[GPU PDSCH] CB%d rate matched (E=%d): first 8 bytes = ", cb, E_cb);
            uint8_t* byte_ptr = (uint8_t*)(rm_diagnostics.data() + cb * rm_words);
            for (int b = 0; b < 8; b++) {
                fprintf(stderr, "%02x ", byte_ptr[b]);
            }
            fprintf(stderr, "\n");
        }
    }
#endif

    // Steps 5-7: fused interleave + scramble + pack_to_bytes.
    int output_bytes = (total_bits + 7) / 8;
    int block_size = 256;

    if (handle->config.enable_scrambling && Q_m >= 2) {
        // The scrambler was launched earlier on scrambler_stream in parallel with
        // TB CRC, segmentation, and LDPC encoding. Now we need to wait for it.
        if (scrambler_launched) {
            // Wait for scrambler stream to complete before using the sequence
            cudaStreamWaitEvent(stream, handle->scrambler_done, 0);
        } else {
            // Fallback: generate scrambling sequence synchronously if parallel launch failed
            nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, total_bits, stream);
            if (scr_status != NR_LDPC_SUCCESS) {
                return scr_status;
            }
            d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);
        }

        // Each thread processes 4 bytes (1 word = 32 bits)
        int num_words = (output_bytes + 3) / 4;
        int num_word_blocks = (num_words + block_size - 1) / block_size;
        interleave_scramble_pack_kernel<<<num_word_blocks, block_size, 0, stream>>>(
            handle->d_rate_matched,
            d_scramble_seq,
            d_output,
            nof_short,    // Number of short CBs
            E_short,      // Bits per short CB
            E_long,       // Bits per long CB
            rm_words,     // words per CB in input (uniform stride)
            num_cbs,
            Q_m,
            total_bits,
            output_bytes);

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
        // Run diagnostic kernel for multi-CB boundary tracing.
        if (num_cbs > 1) {
            cudaStreamSynchronize(stream);
            pdsch_cb_boundary_diagnostics_kernel<<<1, 1, 0, stream>>>(
                handle->d_rate_matched,
                d_scramble_seq,
                nof_short, E_short, E_long, rm_words, Q_m, total_bits);
            cudaStreamSynchronize(stream);
        }
#endif

#ifdef OCUDU_PHY_CUDA_PDSCH_DIAGNOSTICS
        // Diagnostics: print scrambling sequence and output bytes.
        {
            cudaStreamSynchronize(stream);
            std::vector<uint32_t> scr_diagnostics(4);
            cudaMemcpy(scr_diagnostics.data(), d_scramble_seq, scr_diagnostics.size() * sizeof(uint32_t), cudaMemcpyDeviceToHost);
            fprintf(stderr, "[GPU PDSCH] Scramble seq (first 4 words): %08x %08x %08x %08x\n",
                    scr_diagnostics[0], scr_diagnostics[1], scr_diagnostics[2], scr_diagnostics[3]);

            std::vector<uint8_t> out_diagnostics(std::min(32, output_bytes));
            cudaMemcpy(out_diagnostics.data(), d_output, out_diagnostics.size() * sizeof(uint8_t), cudaMemcpyDeviceToHost);
            fprintf(stderr, "[GPU PDSCH] Output bytes (first %zu): ", out_diagnostics.size());
            for (size_t i = 0; i < out_diagnostics.size(); i++) {
                fprintf(stderr, "%02x ", out_diagnostics[i]);
            }
            fprintf(stderr, "\n");

            // For multi-CB, also print bytes around the CB boundary
            if (num_cbs > 1 && E_short > 0) {
                // First byte of CB1 region
                int cb_boundary_byte = E_short / 8;
                if (cb_boundary_byte + 8 <= output_bytes) {
                    std::vector<uint8_t> boundary_diagnostics(16);
                    cudaMemcpy(boundary_diagnostics.data(), d_output + cb_boundary_byte - 8, 16 * sizeof(uint8_t), cudaMemcpyDeviceToHost);
                    fprintf(stderr, "[GPU PDSCH] Bytes at CB boundary (byte %d): ", cb_boundary_byte);
                    for (int i = 0; i < 16; i++) {
                        fprintf(stderr, "%02x ", boundary_diagnostics[i]);
                    }
                    fprintf(stderr, "\n");
                }
            }
        }
#endif
    } else {
        // FALLBACK: Separate kernels for edge cases (BPSK or no scrambling)
        int total_words = (total_bits + 31) / 32;
        cudaMemsetAsync(handle->d_interleaved, 0, total_words * sizeof(uint32_t), stream);

        int num_thread_blocks = (total_bits + block_size - 1) / block_size;
        if (Q_m >= 2) {
            interleave_and_compact_kernel<<<num_thread_blocks, block_size, 0, stream>>>(
                handle->d_rate_matched, handle->d_interleaved,
                nof_short, E_short, E_long, rm_words, num_cbs, Q_m, total_bits);
        } else {
            compact_cb_bits_kernel<<<num_thread_blocks, block_size, 0, stream>>>(
                handle->d_rate_matched, handle->d_interleaved,
                nof_short, E_short, E_long, rm_words, num_cbs, total_bits);
        }

        uint32_t* d_final_output = handle->d_interleaved;
        if (handle->config.enable_scrambling) {
            nr_ldpc_status_t scr_status = scrambler_scramble(handle->scrambler,
                handle->d_interleaved, handle->d_scrambled, total_bits, stream);
            if (scr_status != NR_LDPC_SUCCESS) return scr_status;
            d_final_output = handle->d_scrambled;
        }

        int num_byte_blocks = (output_bytes + block_size - 1) / block_size;
        bits_to_bytes_kernel<<<num_byte_blocks, block_size, 0, stream>>>(
            d_final_output, d_output, output_bytes);
    }

    return NR_LDPC_SUCCESS;
}

int tb_encoder_get_output_bits(tb_encoder_handle_t handle) {
    return handle ? handle->config.num_allocated_res : 0;
}

int tb_encoder_get_num_code_blocks(tb_encoder_handle_t handle) {
    return handle ? handle->tb_cfg.num_code_blocks : 0;
}

int tb_encoder_get_base_graph(tb_encoder_handle_t handle) {
    return handle ? handle->tb_cfg.ldpc_cfg.base_graph : 0;
}

int tb_encoder_get_lifting_size(tb_encoder_handle_t handle) {
    return handle ? handle->tb_cfg.ldpc_cfg.lifting_size : 0;
}

// ============================================================================
// TB Encoder Bit-Level Output (for BLER testing without modulation)
// ============================================================================

/// \brief Encode transport block to raw scrambled bits (no modulation)
///
/// Outputs the full rate-matched bit stream (sum of all CB E values) suitable
/// for feeding directly to the TB decoder as LLRs.
///
/// Pipeline: TB CRC → CB Seg → CB CRC → LDPC → Rate Match → Scramble → Bits
nr_ldpc_status_t tb_encoder_encode_bits(tb_encoder_handle_t handle,
                                        const uint8_t* d_tb_input,
                                        uint8_t* d_output,
                                        cudaStream_t stream) {
    if (!handle || !d_tb_input || !d_output) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    // Steps 1-4: Same as regular encoder (CRC, segment, LDPC, rate match)
    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;

    // Initialize CB CRC24B table
    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    // Step 1: TB CRC
    if (handle->tb_cfg.tb_crc_bits == 24) {
        crc24a_compute(d_tb_input, handle->config.tb_size_bits, handle->d_crc, stream);
    } else {
        uint16_t* d_crc16 = (uint16_t*)handle->d_crc;
        crc16_compute(d_tb_input, handle->config.tb_size_bits, d_crc16, stream);
    }

    // Step 2: Fused segment + attach CRCs
    fused_tb_segment_crc_kernel<<<handle->tb_cfg.num_code_blocks, 256, 0, stream>>>(
        d_tb_input,
        handle->d_crc,
        handle->d_cb_bits,
        handle->config.tb_size_bits,
        handle->tb_cfg.tb_crc_bits,
        ldpc_input_bits,  // K = Kb * Z (LDPC block size)
        handle->tb_cfg.cb_crc_bits,
        handle->tb_cfg.num_code_blocks,
        cb_words,
        handle->tb_cfg.ldpc_cfg.num_filler_bits);

    // Step 3: LDPC encoding
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);
    ldpc_encoder_encode_batch(handle->ldpc_enc,
                              handle->d_cb_bits, handle->d_encoded_bits,
                              handle->tb_cfg.num_code_blocks, stream);

    // Step 4: Rate matching
    int num_cbs = handle->tb_cfg.num_code_blocks;
    int nof_short = handle->nof_short_segments;
    int E_short = handle->E_short;
    int E_long = handle->E_long;
    int rm_words = (E_long + 31) / 32;

    cudaMemsetAsync(handle->d_rate_matched, 0,
                    num_cbs * rm_words * sizeof(uint32_t), stream);

    if (nof_short == num_cbs) {
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        rate_matcher_match_batch(handle->rate_matcher,
                                handle->d_encoded_bits,
                                handle->d_rate_matched,
                                num_cbs,
                                stream);
    } else if (nof_short == 0) {
        rate_matcher_match_batch(handle->rate_matcher,
                                handle->d_encoded_bits,
                                handle->d_rate_matched,
                                num_cbs,
                                stream);
    } else {
        // Mixed short/long CBs
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits,
                                         handle->d_rate_matched,
                                         nof_short,
                                         rm_words,
                                         stream);

        nr_rate_match_config_t rm_cfg_long = {
            .E = E_long,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_long);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits + nof_short * encoded_words,
                                         handle->d_rate_matched + nof_short * rm_words,
                                         num_cbs - nof_short,
                                         rm_words,
                                         stream);
    }

    // Step 5: Interleave, scramble, and pack to bytes
    // Use the SAME kernel as regular encoder to ensure compatibility with decoder
    int Q_m = handle->config.modulation_order;
    // Calculate actual total E bits (sum of all CB rate-matched lengths)
    int total_E_bits = nof_short * E_short + (num_cbs - nof_short) * E_long;
    int output_bytes = (total_E_bits + 7) / 8;

    // Generate scrambling sequence
    const uint32_t* d_scramble_seq = nullptr;
    if (handle->config.enable_scrambling) {
        nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, total_E_bits, stream);
        if (scr_status != NR_LDPC_SUCCESS) {
            return scr_status;
        }
        d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);
    }

    // Use the SAME interleave+scramble+pack kernel as regular encoder
    // This ensures bit ordering matches what the decoder expects
    int block_size = 256;
    int num_words = (output_bytes + 3) / 4;
    int num_word_blocks = (num_words + block_size - 1) / block_size;
    interleave_scramble_pack_kernel<<<num_word_blocks, block_size, 0, stream>>>(
        handle->d_rate_matched,
        d_scramble_seq,
        d_output,
        nof_short,
        E_short,
        E_long,
        rm_words,
        num_cbs,
        Q_m,
        total_E_bits,
        output_bytes);

    return NR_LDPC_SUCCESS;
}

/// \brief CUDA kernel: Interleave + Scramble + output UNPACKED bits (WITH interleaving, NO byte packing)
///
/// This kernel is designed for bits-only interface with QAM modulation preparation.
/// It reads rate-matched bits, applies bit interleaving, applies scrambling, and writes unpacked bits.
///
/// Pipeline: Rate matched bits → Bit interleaving → Scrambling → Unpacked bits (uint8_t values 0 or 1)
///
/// The interleaving is per 3GPP TS 38.212 Section 5.4.2.2 (QAM bit interleaving).
/// This ensures the bits are ordered correctly for QAM modulation, matching what the decoder expects.
///
/// \param d_rate_matched Input rate-matched bits (packed in uint32_t words, per-CB layout)
/// \param d_scramble_seq Scrambling sequence (packed in uint32_t words, MSB-first)
/// \param d_output_bits  Output unpacked bits (uint8_t array, values 0 or 1)
/// \param nof_short      Number of CBs with E_short
/// \param E_short        Rate-matched length for short CBs
/// \param E_long         Rate-matched length for long CBs
/// \param words_per_cb   Words per CB in input (based on E_long)
/// \param Q_m            Modulation order (2=QPSK, 4=16QAM, 6=64QAM)
/// \param total_bits     Total output bits
__global__ void interleave_scramble_to_unpacked_bits_kernel(
    const uint32_t* __restrict__ d_rate_matched,
    const uint32_t* __restrict__ d_scramble_seq,
    uint8_t* __restrict__ d_output_bits,
    int nof_short,
    int E_short,
    int E_long,
    int words_per_cb,
    int Q_m,
    int total_bits,
    bool enable_interleaving
) {
    // Each thread processes one output bit
    int out_bit_idx = blockIdx.x * blockDim.x + threadIdx.x;
    if (out_bit_idx >= total_bits) return;

    // Step 1: Find which CB and bit position in output stream
    int short_cb_total_bits = nof_short * E_short;
    int cb_idx, bit_in_cb, bits_per_cb;

    if (out_bit_idx < short_cb_total_bits) {
        // In the short CB region
        cb_idx = out_bit_idx / E_short;
        bit_in_cb = out_bit_idx % E_short;
        bits_per_cb = E_short;
    } else {
        // In the long CB region
        int offset = out_bit_idx - short_cb_total_bits;
        cb_idx = nof_short + offset / E_long;
        bit_in_cb = offset % E_long;
        bits_per_cb = E_long;
    }

    // Step 2: Apply optional QAM bit interleaving (3GPP TS 38.212 Section 5.4.2.2)
    // Interleaving formula: output_bit[j*Q_m + i] = input_bit[i*K + j]
    // where K = E/Q_m, i = bit_in_cb % Q_m, j = bit_in_cb / Q_m
    // So for output position p = j*Q_m+i, input is at i*K+j
    int in_bit_in_cb;
    if (enable_interleaving && Q_m > 1) {
        // Number of symbols
        int K = bits_per_cb / Q_m;
        // Bit position within symbol (0 to Q_m-1)
        int i = bit_in_cb % Q_m;
        // Symbol index (0 to K-1)
        int j = bit_in_cb / Q_m;
        // Correct interleaved position (same as interleave_scramble_pack_kernel)
        in_bit_in_cb = i * K + j;
    } else {
        // No interleaving
        in_bit_in_cb = bit_in_cb;
    }

    // Step 3: Read from rate matched buffer (MSB-first within each uint32_t word)
    int in_word = cb_idx * words_per_cb + in_bit_in_cb / 32;
    int in_bit_in_word = in_bit_in_cb % 32;
    int in_byte_in_word = in_bit_in_word / 8;
    // MSB-first within byte
    int in_bit_in_byte = 7 - (in_bit_in_word % 8);
    int in_bit_pos = in_byte_in_word * 8 + in_bit_in_byte;
    uint32_t bit = (d_rate_matched[in_word] >> in_bit_pos) & 1u;

    // Step 4: Apply scrambling (MSB-first to match gold_sequence_generate_kernel)
    if (d_scramble_seq != nullptr) {
        int scr_word_idx = out_bit_idx / 32;
        // MSB-first: bit 0 at position 31
        int scr_bit_pos = 31 - (out_bit_idx % 32);
        uint32_t scr_bit = (d_scramble_seq[scr_word_idx] >> scr_bit_pos) & 1u;
        bit ^= scr_bit;
    }

    // Step 5: Write unpacked bit (0 or 1)
    d_output_bits[out_bit_idx] = (uint8_t)bit;
}

/// \brief TB encoder with UNPACKED BITS output (optional interleaving, NO byte packing)
///
/// This is designed for bits-only interface for PyTorch training loops.
/// Input: unpacked TB bits [tbs_bits] uint8_t, values 0 or 1
/// Output: unpacked coded bits [total_E_bits] uint8_t, values 0 or 1
///
/// Pipeline: TB CRC → CB Seg → CB CRC → LDPC → Rate Match → [Interleave] → Scramble → Unpacked bits
///
/// NOTE: Optionally includes QAM bit interleaving (per 3GPP TS 38.212 Section 5.4.2.2) but NO byte packing.
///       The bits are (optionally) interleaved and scrambled, matching the full TX chain, but output as unpacked bits.
///
/// \param handle TB encoder handle
/// \param d_tb_input Input TB bits (packed in bytes, LSB-first)
/// \param d_output Output coded bits (unpacked, uint8_t array, values 0 or 1)
/// \param enable_interleaving Enable QAM bit interleaving (true/false)
/// \param stream CUDA stream
/// \return Status code
nr_ldpc_status_t tb_encoder_encode_to_unpacked_bits(tb_encoder_handle_t handle,
                                                     const uint8_t* d_tb_input,
                                                     uint8_t* d_output,
                                                     bool enable_interleaving,
                                                     cudaStream_t stream) {
    if (!handle || !d_tb_input || !d_output) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    // Steps 1-4: Same as regular encoder (CRC, segment, LDPC, rate match)
    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;

    // Initialize CB CRC24B table
    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    // Step 1: TB CRC
    if (handle->tb_cfg.tb_crc_bits == 24) {
        crc24a_compute(d_tb_input, handle->config.tb_size_bits, handle->d_crc, stream);
    } else {
        uint16_t* d_crc16 = (uint16_t*)handle->d_crc;
        crc16_compute(d_tb_input, handle->config.tb_size_bits, d_crc16, stream);
    }

    // Step 2: Fused segment + attach CRCs
    fused_tb_segment_crc_kernel<<<handle->tb_cfg.num_code_blocks, 256, 0, stream>>>(
        d_tb_input,
        handle->d_crc,
        handle->d_cb_bits,
        handle->config.tb_size_bits,
        handle->tb_cfg.tb_crc_bits,
        ldpc_input_bits,  // K = Kb * Z (LDPC block size)
        handle->tb_cfg.cb_crc_bits,
        handle->tb_cfg.num_code_blocks,
        cb_words,
        handle->tb_cfg.ldpc_cfg.num_filler_bits);

    // Step 3: LDPC encoding
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);
    ldpc_encoder_encode_batch(handle->ldpc_enc,
                              handle->d_cb_bits, handle->d_encoded_bits,
                              handle->tb_cfg.num_code_blocks, stream);

    // Step 4: Rate matching
    int num_cbs = handle->tb_cfg.num_code_blocks;
    int nof_short = handle->nof_short_segments;
    int E_short = handle->E_short;
    int E_long = handle->E_long;
    int rm_words = (E_long + 31) / 32;

    cudaMemsetAsync(handle->d_rate_matched, 0,
                    num_cbs * rm_words * sizeof(uint32_t), stream);

    if (nof_short == num_cbs) {
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        rate_matcher_match_batch(handle->rate_matcher,
                                handle->d_encoded_bits,
                                handle->d_rate_matched,
                                num_cbs,
                                stream);
    } else if (nof_short == 0) {
        rate_matcher_match_batch(handle->rate_matcher,
                                handle->d_encoded_bits,
                                handle->d_rate_matched,
                                num_cbs,
                                stream);
    } else {
        // Mixed short/long CBs
        nr_rate_match_config_t rm_cfg_short = {
            .E = E_short,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_short);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits,
                                         handle->d_rate_matched,
                                         nof_short,
                                         rm_words,
                                         stream);

        nr_rate_match_config_t rm_cfg_long = {
            .E = E_long,
            .Q_m = handle->config.modulation_order,
            .rv = handle->config.redundancy_version,
            .N_cb = 0,
            .k0 = 0,
            .limited_buffer = false
        };
        rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg_long);
        rate_matcher_match_batch_strided(handle->rate_matcher,
                                         handle->d_encoded_bits + nof_short * encoded_words,
                                         handle->d_rate_matched + nof_short * rm_words,
                                         num_cbs - nof_short,
                                         rm_words,
                                         stream);
    }

    // Step 5: Scramble and output unpacked bits
    int total_E_bits = nof_short * E_short + (num_cbs - nof_short) * E_long;

    // Generate scrambling sequence
    const uint32_t* d_scramble_seq = nullptr;
    if (handle->config.enable_scrambling) {
        nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, total_E_bits, stream);
        if (scr_status != NR_LDPC_SUCCESS) {
            return scr_status;
        }
        d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);
    }

    // Launch kernel to output unpacked bits (with optional interleaving)
    int block_size = 256;
    int num_blocks = (total_E_bits + block_size - 1) / block_size;
    int Q_m = handle->config.modulation_order;
    interleave_scramble_to_unpacked_bits_kernel<<<num_blocks, block_size, 0, stream>>>(
        handle->d_rate_matched,
        d_scramble_seq,
        d_output,
        nof_short,
        E_short,
        E_long,
        rm_words,
        Q_m,
        total_E_bits,
        enable_interleaving);

    return NR_LDPC_SUCCESS;
}

/// \brief Get total E bits (sum of all CB rate-matched lengths)
///
/// Returns the actual sum of E values across all code blocks.
int tb_encoder_get_total_E_bits(tb_encoder_handle_t handle) {
    if (!handle) return 0;
    int nof_short = handle->nof_short_segments;
    int E_short = handle->E_short;
    int E_long = handle->E_long;
    int num_cbs = handle->tb_cfg.num_code_blocks;
    return nof_short * E_short + (num_cbs - nof_short) * E_long;
}

static bool should_use_multi_cta_crc24a(tb_encoder_ctx* handle) {
    if ((handle == nullptr) || (handle->tb_cfg.tb_crc_bits != 24) ||
        (handle->d_crc_chunk_crcs == nullptr) || (handle->d_crc_chunk_sizes == nullptr)) {
        return false;
    }

    const char* forced_kernel = std::getenv("OCUDU_CRC24A_KERNEL");
    if (forced_kernel != nullptr) {
        return std::strcmp(forced_kernel, "multi") == 0;
    }

    // Default on: with the 256-thread partial-reduce blocks and warp combine, the multi-CTA path
    // beats the single-block kernel for the large TBs admitted by the min-bytes gate below
    // (TB CRC 28.8 us -> ~11 us for a 100 MHz 4-layer MCS27 TB on GB10).
    if (!env_flag_enabled_default("OCUDU_CRC24A_MULTI_CTA", true)) {
        return false;
    }

    if ((handle->config.tb_size_bits & 7) != 0) {
        return false;
    }

    const int tb_bytes = handle->config.tb_size_bits / 8;
    const int min_bytes = env_int_default("OCUDU_CRC24A_MULTI_CTA_MIN_BYTES", 98304);
    const int required_chunks =
        (tb_bytes + PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES - 1) / PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES;
    return (tb_bytes >= min_bytes) && (required_chunks > 1) && (required_chunks <= handle->alloc_crc_chunks);
}

struct tb_bf16_grid_output {
    const uint32_t* d_re_offsets = nullptr;
    uint16_t* d_grid_bf16 = nullptr;
    int symbol_offset = 0;
    int nof_re = 0;
    int nof_ports = 0;
    int nof_layers = 0;
    int nof_grid_re_per_port = 0;
    float weight_real = 0.0f;
};

static nr_ldpc_status_t tb_encoder_encode_uncaptured(tb_encoder_handle_t handle,
                                                     const uint8_t* d_tb_input,
                                                     const uint32_t* d_precomputed_tb_crc,
                                                     int8_t* d_symbols_int8,
                                                     const tb_bf16_grid_output* grid_output,
                                                     cudaStream_t stream) {
    if (!handle || !d_tb_input) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if ((grid_output == nullptr) && (d_symbols_int8 == nullptr)) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (grid_output != nullptr &&
        ((grid_output->d_re_offsets == nullptr) || (grid_output->d_grid_bf16 == nullptr) ||
         (grid_output->symbol_offset < 0) || (grid_output->nof_re <= 0) ||
         (grid_output->nof_ports <= 0) || (grid_output->nof_layers <= 0) ||
         (grid_output->nof_grid_re_per_port <= 0) ||
         ((grid_output->nof_layers > 1) && (grid_output->nof_layers != grid_output->nof_ports)))) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    // GPU-resident PDSCH TX path:
    // 1. TB CRC compute.
    // 2. Fused segment + TB CRC + CB CRC.
    // 3. LDPC encode.
    // 4. Fused rate-match + interleave + scramble + modulate.

    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;
    int num_cbs = handle->tb_cfg.num_code_blocks;

    // Initialize CB CRC table for segmentation kernel
    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    const uint32_t* d_tb_crc = d_precomputed_tb_crc;

    // Step 1: Compute TB CRC using the optimized GPU-resident kernel unless an
    // explicit opt-in path supplied a trusted precomputed device CRC.
    if (d_tb_crc != nullptr) {
        if (handle->tb_cfg.tb_crc_bits != 24) {
            return NR_LDPC_ERROR_INVALID_CONFIG;
        }
    } else if (handle->tb_cfg.tb_crc_bits == 24) {
        if (should_use_multi_cta_crc24a(handle)) {
            nr_ldpc_status_t crc_status =
                crc24a_compute_with_scratch(d_tb_input,
                                            handle->config.tb_size_bits,
                                            handle->d_crc,
                                            handle->d_crc_chunk_crcs,
                                            handle->d_crc_chunk_sizes,
                                            handle->alloc_crc_chunks,
                                            PDSCH_CRC24A_MULTI_CTA_CHUNK_BYTES,
                                            stream);
            if (crc_status != NR_LDPC_SUCCESS) {
                return crc_status;
            }
        } else {
            crc24a_compute(d_tb_input, handle->config.tb_size_bits, handle->d_crc, stream);
        }
        d_tb_crc = handle->d_crc;
    } else {
        crc16_compute(d_tb_input, handle->config.tb_size_bits, (uint16_t*)handle->d_crc, stream);
        d_tb_crc = handle->d_crc;
    }

    // Step 2: Fused segmentation + CB CRC (uses pre-computed TB CRC)
    fused_tb_segment_crc_kernel<<<num_cbs, 256, 0, stream>>>(
        d_tb_input,
        d_tb_crc,
        handle->d_cb_bits,
        handle->config.tb_size_bits,
        handle->tb_cfg.tb_crc_bits,
        ldpc_input_bits,  // K = Kb * Z (LDPC block size)
        handle->tb_cfg.cb_crc_bits,
        num_cbs,
        cb_words,
        handle->tb_cfg.ldpc_cfg.num_filler_bits);

    // Generate or reuse the packed Gold sequence. The scrambler caches by
    // length/offset, so steady-state slots avoid per-symbol LFSR jumps without
    // adding a recurring sequence generation kernel.
    int total_bits = handle->config.num_allocated_res;
    nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, total_bits, stream);
    if (scr_status != NR_LDPC_SUCCESS) {
        return scr_status;
    }
    const uint32_t* d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);

    // Common parameters
    int Q_m = handle->config.modulation_order;
    int nof_short = handle->nof_short_segments;
    int E_short = handle->E_short;
    int E_long = handle->E_long;
    int num_symbols = total_bits / Q_m;

    // LDPC parameters for rate matching
    int Z = handle->tb_cfg.ldpc_cfg.lifting_size;
    int Kb = (handle->tb_cfg.ldpc_cfg.base_graph == 1) ? 22 : 10;
    int N_cols = (handle->tb_cfg.ldpc_cfg.base_graph == 1) ? 68 : 52;
    int N_full = N_cols * Z;
    int N_cb = N_full - 2 * Z;
    int F = handle->tb_cfg.ldpc_cfg.num_filler_bits;
    // Kd = position where filler bits start in circular buffer
    // CPU filler range is [K - F, K) where K = (Kb-2)*Z
    // GPU's fused_rate_match_index skips [Kd, Kd+F), so Kd must be K - F
    int Kd = Kb * Z - 2 * Z - F;
    int puncture_offset = 2 * Z;

    // Compute k0 from RV per 3GPP TS 38.212 Table 5.4.2.1-2
    int bg = handle->tb_cfg.ldpc_cfg.base_graph;
    int rv = handle->config.redundancy_version;
    int k0 = rate_matcher_compute_k0(bg, Z, rv, N_cb);

    // Separate LDPC encode from the fused RM/interleave/scramble/modulate kernel.
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);

    // Step 4: Standard LDPC encode (full codewords)
    // LDPC runs on main stream, in parallel with scrambler on secondary stream
    ldpc_encoder_encode_batch(handle->ldpc_enc,
                              handle->d_cb_bits, handle->d_encoded_bits,
                              num_cbs, stream);

    // Step 5: Fused RM + Interleave + Scramble + Modulate → INT8
    pdsch_fused_tx_config_t fused_cfg = {};
    fused_cfg.N_cb = N_cb;
    fused_cfg.N_full = N_full;
    // RV-dependent start position
    fused_cfg.k0 = k0;
    fused_cfg.Kd = Kd;
    fused_cfg.F = F;
    fused_cfg.puncture_offset = puncture_offset;
    fused_cfg.encoded_stride = encoded_words;
    fused_cfg.nof_short = nof_short;
    fused_cfg.E_short = E_short;
    fused_cfg.E_long = E_long;
    fused_cfg.num_cbs = num_cbs;
    fused_cfg.mod_order = Q_m;
    fused_cfg.total_symbols = num_symbols;

    int ret = 0;
    if (grid_output != nullptr) {
        ret = pdsch_fused_encode_to_bf16_grid_precomputed(handle->d_encoded_bits,
                                                          d_scramble_seq,
                                                          grid_output->d_re_offsets,
                                                          grid_output->d_grid_bf16,
                                                          &fused_cfg,
                                                          grid_output->symbol_offset,
                                                          grid_output->nof_re,
                                                          grid_output->nof_ports,
                                                          grid_output->nof_layers,
                                                          grid_output->nof_grid_re_per_port,
                                                          grid_output->weight_real,
                                                          stream);
    } else {
        ret = pdsch_fused_encode_to_symbols_int8_precomputed(
            handle->d_encoded_bits, d_scramble_seq, d_symbols_int8, &fused_cfg, stream);
    }

    if (ret != 0) {
        return NR_LDPC_ERROR_CUDA_FAILED;
    }

    return NR_LDPC_SUCCESS;
}

static nr_ldpc_status_t tb_encoder_encode_uncaptured_from_key(tb_encoder_handle_t handle,
                                                              const tb_symbol_graph_key& key)
{
    tb_bf16_grid_output grid_output = {};
    const tb_bf16_grid_output* grid_output_ptr = nullptr;
    if (key.output_bf16_grid) {
        float weight_real = 0.0F;
        std::memcpy(&weight_real, &key.weight_real_bits, sizeof(weight_real));
        grid_output.d_re_offsets = key.d_re_offsets;
        grid_output.d_grid_bf16 = key.d_grid_bf16;
        grid_output.symbol_offset = key.symbol_offset;
        grid_output.nof_re = key.nof_re;
        grid_output.nof_ports = key.nof_ports;
        grid_output.nof_layers = key.nof_layers;
        grid_output.nof_grid_re_per_port = key.nof_grid_re_per_port;
        grid_output.weight_real = weight_real;
        grid_output_ptr = &grid_output;
    }
    return tb_encoder_encode_uncaptured(
        handle, key.d_tb_input, key.d_tb_crc, key.d_symbols_int8, grid_output_ptr, key.stream);
}

static tb_symbol_graph_entry* find_tb_symbol_graph_entry(tb_encoder_ctx* handle,
                                                         const tb_symbol_graph_key& key) {
    for (auto& entry : handle->symbol_graphs) {
        if (entry.exec != nullptr && entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

static tb_symbol_graph_entry* reserve_tb_symbol_graph_entry(tb_encoder_ctx* handle) {
    if (handle->symbol_graphs.size() < PDSCH_TB_SYMBOL_GRAPH_CACHE_LIMIT) {
        handle->symbol_graphs.push_back({});
        return &handle->symbol_graphs.back();
    }

    auto* victim = &handle->symbol_graphs.front();
    for (auto& entry : handle->symbol_graphs) {
        if (entry.use_counter < victim->use_counter) {
            victim = &entry;
        }
    }
    destroy_tb_symbol_graph_entry(*victim);
    return victim;
}

static bool launch_cached_tb_symbol_graph(tb_encoder_ctx* handle, const tb_symbol_graph_key& key) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    tb_symbol_graph_entry* entry = find_tb_symbol_graph_entry(handle, key);
    if (entry == nullptr) {
        return false;
    }

    if (cudaGraphLaunch(entry->exec, key.stream) == cudaSuccess) {
        entry->use_counter = ++handle->symbol_graph_use_counter;
        return true;
    }

    destroy_tb_symbol_graph_entry(*entry);
    (void)cudaGetLastError();
    return false;
}

static bool should_capture_tb_symbol_graph(tb_encoder_ctx* handle, const tb_symbol_graph_key& key) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    if (handle->symbol_graph_capture_failed) {
        return false;
    }
    if (handle->pending_symbol_graph_key_valid && handle->pending_symbol_graph_key == key) {
        return true;
    }

    handle->pending_symbol_graph_key = key;
    handle->pending_symbol_graph_key_valid = true;
    return false;
}

static void mark_tb_symbol_graph_capture_failed(tb_encoder_ctx* handle) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    handle->symbol_graph_capture_failed = true;
    handle->pending_symbol_graph_key_valid = false;
}

static nr_ldpc_status_t capture_and_launch_tb_symbol_graph(tb_encoder_ctx* handle,
                                                           const tb_symbol_graph_key& key) {
    if (cudaStreamBeginCapture(key.stream, cudaStreamCaptureModeThreadLocal) != cudaSuccess) {
        (void)cudaGetLastError();
        mark_tb_symbol_graph_capture_failed(handle);
        return tb_encoder_encode_uncaptured_from_key(handle, key);
    }

    nr_ldpc_status_t capture_status = tb_encoder_encode_uncaptured_from_key(handle, key);

    cudaGraph_t captured_graph = nullptr;
    cudaError_t end_status = cudaStreamEndCapture(key.stream, &captured_graph);
    if (capture_status != NR_LDPC_SUCCESS || end_status != cudaSuccess || captured_graph == nullptr) {
        if (captured_graph != nullptr) {
            cudaGraphDestroy(captured_graph);
        }
        (void)cudaGetLastError();
        mark_tb_symbol_graph_capture_failed(handle);
        return tb_encoder_encode_uncaptured_from_key(handle, key);
    }

    cudaGraphExec_t graph_exec = nullptr;
    if (cudaGraphInstantiate(&graph_exec, captured_graph, nullptr, nullptr, 0) != cudaSuccess) {
        cudaGraphDestroy(captured_graph);
        (void)cudaGetLastError();
        mark_tb_symbol_graph_capture_failed(handle);
        return tb_encoder_encode_uncaptured_from_key(handle, key);
    }

    {
        std::lock_guard<std::mutex> lock(handle->graph_mutex);
        tb_symbol_graph_entry* entry = reserve_tb_symbol_graph_entry(handle);
        entry->key = key;
        entry->graph = captured_graph;
        entry->exec = graph_exec;
        entry->use_counter = ++handle->symbol_graph_use_counter;
        handle->pending_symbol_graph_key_valid = false;

        if (cudaGraphLaunch(entry->exec, key.stream) == cudaSuccess) {
            return NR_LDPC_SUCCESS;
        }

        destroy_tb_symbol_graph_entry(*entry);
    }

    (void)cudaGetLastError();
    return tb_encoder_encode_uncaptured_from_key(handle, key);
}

static nr_ldpc_status_t tb_encoder_encode_to_symbols_int8_maybe_precomputed_crc(tb_encoder_handle_t handle,
                                                                                 const uint8_t* d_tb_input,
                                                                                 const uint32_t* d_tb_crc,
                                                                                 int8_t* d_symbols_int8,
                                                                                 cudaStream_t stream) {
    if (!handle || !d_tb_input || !d_symbols_int8) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    cudaStreamCaptureStatus capture_status = cudaStreamCaptureStatusNone;
    if ((stream != nullptr) && (cudaStreamIsCapturing(stream, &capture_status) == cudaSuccess) &&
        (capture_status != cudaStreamCaptureStatusNone)) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, d_tb_crc, d_symbols_int8, nullptr, stream);
    }
    if (!pdsch_cuda_graphs_enabled() || stream == nullptr) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, d_tb_crc, d_symbols_int8, nullptr, stream);
    }

    tb_symbol_graph_key key = {};
    key.d_tb_input = d_tb_input;
    key.d_tb_crc = d_tb_crc;
    key.d_symbols_int8 = d_symbols_int8;
    key.stream = stream;

    if (launch_cached_tb_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }

    if (!should_capture_tb_symbol_graph(handle, key)) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, d_tb_crc, d_symbols_int8, nullptr, stream);
    }

    std::lock_guard<std::mutex> capture_lock(pdsch_cuda_graph_capture_mutex());
    if (launch_cached_tb_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }
    return capture_and_launch_tb_symbol_graph(handle, key);
}

nr_ldpc_status_t tb_encoder_encode_to_symbols_int8(tb_encoder_handle_t handle,
                                                    const uint8_t* d_tb_input,
                                                    int8_t* d_symbols_int8,
                                                    cudaStream_t stream) {
    return tb_encoder_encode_to_symbols_int8_maybe_precomputed_crc(
        handle, d_tb_input, nullptr, d_symbols_int8, stream);
}

nr_ldpc_status_t tb_encoder_encode_to_symbols_int8_precomputed_crc(tb_encoder_handle_t handle,
                                                                    const uint8_t* d_tb_input,
                                                                    const uint32_t* d_tb_crc,
                                                                    int8_t* d_symbols_int8,
                                                                    cudaStream_t stream) {
    if (d_tb_crc == nullptr) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    return tb_encoder_encode_to_symbols_int8_maybe_precomputed_crc(
        handle, d_tb_input, d_tb_crc, d_symbols_int8, stream);
}

nr_ldpc_status_t tb_encoder_encode_to_bf16_grid(tb_encoder_handle_t handle,
                                                 const uint8_t* d_tb_input,
                                                 const uint32_t* d_re_offsets,
                                                 uint16_t* d_grid_bf16,
                                                 int symbol_offset,
                                                 int nof_re,
                                                 int nof_ports,
                                                 int nof_layers,
                                                 int nof_grid_re_per_port,
                                                 float weight_real,
                                                 cudaStream_t stream) {
    if (!handle || !d_tb_input || !d_re_offsets || !d_grid_bf16 || symbol_offset < 0 || nof_re <= 0 ||
        nof_ports <= 0 || nof_layers <= 0 || nof_grid_re_per_port <= 0 ||
        ((nof_layers > 1) && (nof_layers != nof_ports))) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    tb_bf16_grid_output grid_output = {};
    grid_output.d_re_offsets = d_re_offsets;
    grid_output.d_grid_bf16 = d_grid_bf16;
    grid_output.symbol_offset = symbol_offset;
    grid_output.nof_re = nof_re;
    grid_output.nof_ports = nof_ports;
    grid_output.nof_layers = nof_layers;
    grid_output.nof_grid_re_per_port = nof_grid_re_per_port;
    grid_output.weight_real = weight_real;

    cudaStreamCaptureStatus capture_status = cudaStreamCaptureStatusNone;
    if ((stream != nullptr) && (cudaStreamIsCapturing(stream, &capture_status) == cudaSuccess) &&
        (capture_status != cudaStreamCaptureStatusNone)) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, nullptr, nullptr, &grid_output, stream);
    }
    if (!pdsch_cuda_graphs_enabled() || stream == nullptr) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, nullptr, nullptr, &grid_output, stream);
    }

    tb_symbol_graph_key key = {};
    key.d_tb_input = d_tb_input;
    key.d_re_offsets = d_re_offsets;
    key.d_grid_bf16 = d_grid_bf16;
    key.stream = stream;
    key.symbol_offset = symbol_offset;
    key.nof_re = nof_re;
    key.nof_ports = nof_ports;
    key.nof_layers = nof_layers;
    key.nof_grid_re_per_port = nof_grid_re_per_port;
    key.weight_real_bits = float_to_bits(weight_real);
    key.output_bf16_grid = true;

    if (launch_cached_tb_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }

    if (!should_capture_tb_symbol_graph(handle, key)) {
        return tb_encoder_encode_uncaptured(handle, d_tb_input, nullptr, nullptr, &grid_output, stream);
    }

    std::lock_guard<std::mutex> capture_lock(pdsch_cuda_graph_capture_mutex());
    if (launch_cached_tb_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }
    return capture_and_launch_tb_symbol_graph(handle, key);
}

nr_ldpc_status_t tb_encoder_warmup(tb_encoder_handle_t handle, cudaStream_t stream) {
    if (!handle) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    // Use a minimal TB configuration to trigger all kernel JIT compilation.
    // This uses a small TB (1024 bits) with single code block and BG2.
    tb_encoder_config_t warmup_cfg = {};
    // Small TB for fast warmup
    warmup_cfg.tb_size_bits = 1024;
    warmup_cfg.num_layers = 1;
    // QPSK
    warmup_cfg.modulation_order = 2;
    // G (coded bits)
    warmup_cfg.num_allocated_res = 2048;
    warmup_cfg.redundancy_version = 0;
    warmup_cfg.code_rate = 0.5f;
    warmup_cfg.n_RNTI = 0x1234;
    warmup_cfg.n_ID = 0;
    warmup_cfg.q = 0;
    warmup_cfg.enable_scrambling = true;

    nr_ldpc_status_t status = tb_encoder_configure(handle, &warmup_cfg);
    if (status != NR_LDPC_SUCCESS) {
        return status;
    }

    // Allocate temporary input buffer
    int tb_bytes = (warmup_cfg.tb_size_bits + 7) / 8;
    uint8_t* d_dummy_input = nullptr;
    cudaError_t err = cudaMalloc(&d_dummy_input, tb_bytes);
    if (err != cudaSuccess) {
        return NR_LDPC_ERROR_CUDA_FAILED;
    }
    cudaMemsetAsync(d_dummy_input, 0, tb_bytes, stream);

    // Allocate temporary output buffer
    int out_bytes = (warmup_cfg.num_allocated_res + 7) / 8;
    uint8_t* d_dummy_output = nullptr;
    err = cudaMalloc(&d_dummy_output, out_bytes);
    if (err != cudaSuccess) {
        cudaFree(d_dummy_input);
        return NR_LDPC_ERROR_CUDA_FAILED;
    }

    // Run the full encode pipeline to trigger JIT compilation
    status = tb_encoder_encode(handle, d_dummy_input, d_dummy_output, stream);

    // Sync to ensure kernels complete before freeing
    cudaStreamSynchronize(stream);

    // Free temporary buffers
    cudaFree(d_dummy_input);
    cudaFree(d_dummy_output);

    return status;
}

// ============================================================================
// Batch TB Encoder Implementation
// ============================================================================

/// \brief Attach pre-computed CRC-24A values to TB buffers
///
/// Grid: (num_tbs), Block: (1)
__global__ void batch_crc24a_attach_kernel(
    uint8_t* __restrict__ d_tb_data,
    const uint32_t* __restrict__ d_crc_values,
    int tb_size_bits,
    int tb_stride_bytes
) {
    int tb_idx = blockIdx.x;
    uint8_t* tb = d_tb_data + tb_idx * tb_stride_bytes;
    uint32_t crc_value = d_crc_values[tb_idx] & 0xFFFFFF;

    int partial_bits = tb_size_bits % 8;
    if (partial_bits == 0) {
        int crc_start_byte = tb_size_bits / 8;
        tb[crc_start_byte] = (crc_value >> 16) & 0xFF;
        tb[crc_start_byte + 1] = (crc_value >> 8) & 0xFF;
        tb[crc_start_byte + 2] = crc_value & 0xFF;
        return;
    }

    int last_tb_byte = tb_size_bits / 8;
    uint8_t tb_byte = tb[last_tb_byte];
    uint8_t mask = (0xFF << (8 - partial_bits)) & 0xFF;
    int crc_bits_in_first = 8 - partial_bits;
    uint8_t crc_top = (crc_value >> (24 - crc_bits_in_first)) & ((1 << crc_bits_in_first) - 1);
    tb[last_tb_byte] = (tb_byte & mask) | crc_top;

    uint32_t remaining_crc = crc_value << crc_bits_in_first;
    tb[last_tb_byte + 1] = (remaining_crc >> 16) & 0xFF;
    tb[last_tb_byte + 2] = (remaining_crc >> 8) & 0xFF;
    tb[last_tb_byte + 3] = remaining_crc & 0xFF;
}

/// \brief Batched fused segmentation for homogeneous TBs.
///
/// This is the multi-TB equivalent of fused_tb_segment_crc_kernel(). Each block
/// processes one CB and derives its TB from blockIdx.x / cbs_per_tb.
__global__ void __launch_bounds__(256, 4) batch_fused_tb_segment_crc_kernel(
    const uint8_t* __restrict__ d_tb_inputs,
    int tb_stride_bytes,
    const uint32_t* __restrict__ d_tb_crc,
    uint32_t* __restrict__ d_cb_output,
    int tb_size_bits,
    int tb_crc_bits,
    int cb_size_bits,
    int cb_crc_bits,
    int cbs_per_tb,
    int cb_stride_words,
    int num_filler_bits)
{
    int global_cb_idx = blockIdx.x;
    int tb_idx = global_cb_idx / cbs_per_tb;
    int cb_idx = global_cb_idx - tb_idx * cbs_per_tb;
    const uint8_t* tb_input = d_tb_inputs + tb_idx * tb_stride_bytes;

    __shared__ uint8_t s_tb_crc[4];
    __shared__ uint32_t s_cb_crc_warp_crcs[8];
    __shared__ int s_cb_crc_warp_bytes[8];

    if (threadIdx.x == 0) {
        uint32_t crc_val = d_tb_crc[tb_idx];
        if (tb_crc_bits == 24) {
            s_tb_crc[0] = (crc_val >> 16) & 0xFF;
            s_tb_crc[1] = (crc_val >> 8) & 0xFF;
            s_tb_crc[2] = crc_val & 0xFF;
        } else {
            s_tb_crc[0] = (crc_val >> 8) & 0xFF;
            s_tb_crc[1] = crc_val & 0xFF;
        }
    }
    __syncthreads();

    int K_prime = cb_size_bits - num_filler_bits;
    int cb_info_bits = K_prime - cb_crc_bits;
    int this_cb_data_bits = cb_info_bits;
    int cb_start_bit = cb_idx * cb_info_bits;
    uint32_t* cb_ptr = d_cb_output + global_cb_idx * cb_stride_words;

    bool byte_aligned_fast_path = ((cb_start_bit | this_cb_data_bits | tb_size_bits | tb_crc_bits) & 7) == 0;

    if (byte_aligned_fast_path) {
        int cb_start_byte = cb_start_bit >> 3;
        int data_bytes = this_cb_data_bits >> 3;
        int tb_bytes = tb_size_bits >> 3;

        for (int word_idx = threadIdx.x; word_idx < cb_stride_words; word_idx += blockDim.x) {
            int byte_base = word_idx << 2;
            uint32_t word = 0;

            #pragma unroll
            for (int byte = 0; byte < 4; ++byte) {
                int local_byte = byte_base + byte;
                uint8_t value = 0;

                if (local_byte < data_bytes) {
                    int tb_byte_idx = cb_start_byte + local_byte;
                    if (tb_byte_idx < tb_bytes) {
                        value = tb_input[tb_byte_idx];
                    } else if (tb_byte_idx < tb_bytes + (tb_crc_bits >> 3)) {
                        value = s_tb_crc[tb_byte_idx - tb_bytes];
                    }
                }

                word |= static_cast<uint32_t>(value) << (8 * byte);
            }

            cb_ptr[word_idx] = word;
        }
    } else {
        for (int word_idx = threadIdx.x; word_idx < cb_stride_words; word_idx += blockDim.x) {
            uint32_t word = 0;
            int base_bit = word_idx * 32;

            for (int b = 0; b < 32; b++) {
                int bit_idx = base_bit + b;
                if (bit_idx >= cb_size_bits) break;

                if (bit_idx < this_cb_data_bits) {
                    int tb_bit_idx = cb_start_bit + bit_idx;
                    uint8_t bit_val = 0;

                    if (tb_bit_idx < tb_size_bits) {
                        int byte_idx = tb_bit_idx / 8;
                        int bit_pos = tb_bit_idx % 8;
                        bit_val = (tb_input[byte_idx] >> (7 - bit_pos)) & 1;
                    } else if (tb_bit_idx < tb_size_bits + tb_crc_bits) {
                        int crc_bit_idx = tb_bit_idx - tb_size_bits;
                        int crc_byte_idx = crc_bit_idx / 8;
                        int crc_bit_pos = crc_bit_idx % 8;
                        bit_val = (s_tb_crc[crc_byte_idx] >> (7 - crc_bit_pos)) & 1;
                    }

                    int byte_in_word = b / 8;
                    int bit_in_byte = 7 - (b % 8);
                    int out_bit_pos = byte_in_word * 8 + bit_in_byte;
                    word |= static_cast<uint32_t>(bit_val) << out_bit_pos;
                }
            }

            cb_ptr[word_idx] = word;
        }
    }

    __syncthreads();

    if (cb_crc_bits > 0) {
        int info_bits = this_cb_data_bits;
        int info_bytes = info_bits / 8;
        uint8_t* cb_bytes = reinterpret_cast<uint8_t*>(cb_ptr);
        uint32_t crc = crc24b_update_bytes_parallel_block(cb_bytes, info_bytes, s_cb_crc_warp_crcs, s_cb_crc_warp_bytes);
        __syncthreads();

        int remainder_bits = info_bits % 8;
        if (threadIdx.x == 0) {
            if (remainder_bits != 0) {
                uint8_t byte_val = cb_bytes[info_bytes] & (0xFF << (8 - remainder_bits));
                uint8_t index = ((crc >> 16) ^ byte_val) & 0xFF;
                crc = ((crc << 8) ^ TB_CRC24B_TABLE[index]) & 0xFFFFFF;
            }

            if (remainder_bits != 0) {
                int reverse_bits = 8 - remainder_bits;
                for (int m = 0; m < reverse_bits; m++) {
                    if (crc & 1) {
                        crc = (crc ^ CRC24B_POLY) >> 1;
                    } else {
                        crc = crc >> 1;
                    }
                }
                crc &= 0xFFFFFF;
            }

            int crc_byte_start = info_bits / 8;
            int crc_bit_offset = info_bits % 8;

            if (crc_bit_offset == 0) {
                cb_bytes[crc_byte_start] = (crc >> 16) & 0xFF;
                cb_bytes[crc_byte_start + 1] = (crc >> 8) & 0xFF;
                cb_bytes[crc_byte_start + 2] = crc & 0xFF;
            } else {
                for (int i = 0; i < 24; i++) {
                    int bit_pos = info_bits + i;
                    int byte_idx_out = bit_pos / 8;
                    int bit_in_byte = 7 - (bit_pos % 8);
                    uint8_t crc_bit = (crc >> (23 - i)) & 1;
                    if (crc_bit) {
                        cb_bytes[byte_idx_out] |= (1 << bit_in_byte);
                    }
                }
            }
        }
    }
}

/// \brief Batch segmentation kernel for multiple TBs
///
/// Grid: (total_cbs), Block: (256)
/// Each block processes one CB from any TB.
__global__ void batch_segment_tb_kernel(
    const uint8_t* __restrict__ d_tbs_with_crc,  // All TBs contiguous
    uint32_t* __restrict__ d_cb_bits,             // All CBs contiguous
    int tb_bits,             // Bits per TB (including CRC)
    int tb_stride_bytes,     // Bytes per TB in input
    int cb_size_bits,        // Bits per CB (before CB CRC)
    int cbs_per_tb,          // CBs per TB
    int cb_stride_words,     // LDPC input words per CB
    int cb_crc_bits          // CB CRC bits (0 or 24)
) {
    int global_cb_idx = blockIdx.x;
    int tb_idx = global_cb_idx / cbs_per_tb;
    int cb_idx = global_cb_idx % cbs_per_tb;

    const uint8_t* tb = d_tbs_with_crc + tb_idx * tb_stride_bytes;

    // Data bits per CB = ceil(tb_bits / cbs_per_tb) = amount to copy from TB+CRC buffer
    // Info bits per CB = data_per_cb - cb_crc_bits = where CB CRC goes
    // tb_bits is TB + TB_CRC total
    int data_per_cb = (tb_bits + cbs_per_tb - 1) / cbs_per_tb;
    int cb_start_bit = cb_idx * data_per_cb;

    for (int word_idx = threadIdx.x; word_idx < cb_stride_words; word_idx += blockDim.x) {
        uint32_t word = 0;

        int base_bit = word_idx * 32;
        for (int b = 0; b < 32; b++) {
            int bit_idx = base_bit + b;
            if (bit_idx >= cb_size_bits) break;

            // Only copy TB data for the data region (0 to data_per_cb-1)
            // Filler region (data_per_cb to cb_size_bits-1) stays 0
            int tb_bit_idx = cb_start_bit + bit_idx;
            if (bit_idx < data_per_cb && tb_bit_idx < tb_bits) {
                int byte_idx = tb_bit_idx / 8;
                int bit_pos = tb_bit_idx % 8;
                uint8_t bit = (tb[byte_idx] >> (7 - bit_pos)) & 1;
                word |= (uint32_t)bit << b;
            }
        }

        d_cb_bits[global_cb_idx * cb_stride_words + word_idx] = word;
    }
}

/// \brief Batch interleave + scramble + pack for multiple TBs
///
/// Same as single-TB version but handles multiple TBs worth of output.
__global__ void batch_interleave_scramble_pack_kernel(
    const uint32_t* __restrict__ d_rate_matched,  // All CBs from all TBs
    const uint32_t* __restrict__ d_scramble_seq,
    uint8_t* __restrict__ d_output,               // All TBs output
    int bits_per_cb,
    int words_per_cb,
    int total_cbs,
    int Q_m,
    int total_bits,
    int num_bytes
) {
    int word_idx = blockIdx.x * blockDim.x + threadIdx.x;
    int base_byte = word_idx * 4;
    if (base_byte >= num_bytes) return;

    uint8_t out[4] = {0, 0, 0, 0};

    for (int b = 0; b < 32 && (base_byte * 8 + b) < total_bits; b++) {
        int global_bit = word_idx * 32 + b;
        if (global_bit >= total_bits) break;

        // Deinterleave
        int cb_idx = global_bit / bits_per_cb;
        int bit_in_cb = global_bit % bits_per_cb;
        int row = bit_in_cb / Q_m;
        int col = bit_in_cb % Q_m;
        int cols = bits_per_cb / Q_m;
        int interleaved_idx = col * cols + row;

        // Read from rate matched buffer (MSB-first within each byte)
        int word_in_cb = interleaved_idx / 32;
        int bit_in_word = interleaved_idx % 32;
        int byte_in_word = bit_in_word / 8;
        // MSB-first within byte
        int bit_in_byte = 7 - (bit_in_word % 8);
        int rm_bit_pos = byte_in_word * 8 + bit_in_byte;
        uint32_t rm_word = d_rate_matched[cb_idx * words_per_cb + word_in_cb];
        uint8_t bit = (rm_word >> rm_bit_pos) & 1;

        // Scramble based on OUTPUT position (after interleaving)
        // MSB-first to match gold_sequence_generate_kernel
        int scr_word_idx = global_bit / 32;
        // MSB-first: bit 0 at position 31
        int scr_bit_pos = 31 - (global_bit % 32);
        uint8_t scr_bit = (d_scramble_seq[scr_word_idx] >> scr_bit_pos) & 1;
        bit ^= scr_bit;

        // Pack
        int byte_offset = b / 8;
        int bit_pos = 7 - (b % 8);
        out[byte_offset] |= (bit << bit_pos);
    }

    // Write output
    for (int i = 0; i < 4 && base_byte + i < num_bytes; i++) {
        d_output[base_byte + i] = out[i];
    }
}

// Batch encoder CUDA graph cache.
//
// Graphs are keyed by the caller-visible device pointers as well as the stream
// and batch size. That keeps graph replay safe for real traffic where each
// allocation can point at different resident buffers. Configuration changes
// destroy the cache before scratch buffers are reallocated.
static constexpr size_t PDSCH_BATCH_SYMBOL_GRAPH_CACHE_LIMIT = 16;

struct tb_batch_symbol_graph_key {
    const uint8_t* d_tb_inputs = nullptr;
    int8_t* d_symbols_int8 = nullptr;
    cudaStream_t stream = nullptr;
    int num_tbs = 0;
};

struct tb_batch_symbol_graph_entry {
    tb_batch_symbol_graph_key key;
    cudaGraph_t graph = nullptr;
    cudaGraphExec_t exec = nullptr;
    uint64_t use_counter = 0;
};

static bool operator==(const tb_batch_symbol_graph_key& lhs, const tb_batch_symbol_graph_key& rhs) {
    return lhs.d_tb_inputs == rhs.d_tb_inputs && lhs.d_symbols_int8 == rhs.d_symbols_int8 &&
           lhs.stream == rhs.stream && lhs.num_tbs == rhs.num_tbs;
}

static bool pdsch_batch_cuda_graphs_enabled() {
    static const bool enabled = pdsch_cuda_graphs_enabled() &&
                                env_flag_enabled_default("OCUDU_PDSCH_BATCH_CUDA_GRAPHS", true);
    return enabled;
}

static void destroy_symbol_graph_entry(tb_batch_symbol_graph_entry& entry) {
    if (entry.exec != nullptr) {
        cudaGraphExecDestroy(entry.exec);
        entry.exec = nullptr;
    }
    if (entry.graph != nullptr) {
        cudaGraphDestroy(entry.graph);
        entry.graph = nullptr;
    }
    entry.key = {};
    entry.use_counter = 0;
}

// Batch encoder context
struct tb_batch_encoder_ctx {
    tb_batch_encoder_config_t config;
    nr_tb_config_t tb_cfg;

    ldpc_encoder_handle_t ldpc_enc;
    rate_matcher_handle_t rate_matcher;
    scrambler_handle_t scrambler;

    // Device buffers for batch processing
    // All TBs with CRC space
    uint8_t* d_tbs_with_crc;
    // All CBs segmented
    uint32_t* d_cb_bits;
    // All CBs encoded
    uint32_t* d_encoded_bits;
    // All CBs rate matched
    uint32_t* d_rate_matched;
    // One TB CRC result per batched TB
    uint32_t* d_crc_results;

    int max_batch_size;
    int cbs_per_tb;
    int tb_input_bytes;
    int tb_with_crc_bytes;
    int output_bits_per_tb;
    int output_bytes_per_tb;
    int nof_short_segments;
    int E_short;
    int E_long;

    std::mutex graph_mutex;
    std::vector<tb_batch_symbol_graph_entry> symbol_graphs;
    tb_batch_symbol_graph_key pending_symbol_graph_key;
    bool pending_symbol_graph_key_valid;
    bool symbol_graph_capture_failed;
    uint64_t symbol_graph_use_counter;
};

static void destroy_symbol_graphs(tb_batch_encoder_ctx* handle) {
    if (handle == nullptr) {
        return;
    }
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    for (auto& entry : handle->symbol_graphs) {
        destroy_symbol_graph_entry(entry);
    }
    handle->symbol_graphs.clear();
    handle->pending_symbol_graph_key = {};
    handle->pending_symbol_graph_key_valid = false;
    handle->symbol_graph_capture_failed = false;
    handle->symbol_graph_use_counter = 0;
}

nr_ldpc_status_t tb_batch_encoder_create(tb_batch_encoder_handle_t* handle) {
    if (!handle) return NR_LDPC_ERROR_INVALID_CONFIG;

    tb_batch_encoder_ctx* ctx = new (std::nothrow) tb_batch_encoder_ctx();
    if (!ctx) return NR_LDPC_ERROR_ALLOC_FAILED;

    nr_ldpc_status_t status = ldpc_encoder_create(&ctx->ldpc_enc);
    if (status != NR_LDPC_SUCCESS) {
        delete ctx;
        return status;
    }

    status = rate_matcher_create(&ctx->rate_matcher);
    if (status != NR_LDPC_SUCCESS) {
        ldpc_encoder_destroy(ctx->ldpc_enc);
        delete ctx;
        return status;
    }

    status = scrambler_create(&ctx->scrambler);
    if (status != NR_LDPC_SUCCESS) {
        rate_matcher_destroy(ctx->rate_matcher);
        ldpc_encoder_destroy(ctx->ldpc_enc);
        delete ctx;
        return status;
    }

    *handle = ctx;
    return NR_LDPC_SUCCESS;
}

void tb_batch_encoder_destroy(tb_batch_encoder_handle_t handle) {
    if (!handle) return;

    destroy_symbol_graphs(handle);

    ldpc_encoder_destroy(handle->ldpc_enc);
    rate_matcher_destroy(handle->rate_matcher);
    scrambler_destroy(handle->scrambler);

    if (handle->d_tbs_with_crc) cudaFree(handle->d_tbs_with_crc);
    if (handle->d_cb_bits) cudaFree(handle->d_cb_bits);
    if (handle->d_encoded_bits) cudaFree(handle->d_encoded_bits);
    if (handle->d_rate_matched) cudaFree(handle->d_rate_matched);
    if (handle->d_crc_results) cudaFree(handle->d_crc_results);

    delete handle;
}

nr_ldpc_status_t tb_batch_encoder_configure(tb_batch_encoder_handle_t handle,
                                             const tb_batch_encoder_config_t* cfg) {
    if (!handle || !cfg) return NR_LDPC_ERROR_INVALID_CONFIG;

    destroy_symbol_graphs(handle);

    handle->config = *cfg;
    handle->max_batch_size = cfg->max_batch_size;

    // Initialize TB configuration.
    nr_ldpc_status_t status = nr_tb_init_config(&handle->tb_cfg,
                                                 cfg->tb_cfg.tb_size_bits,
                                                 cfg->tb_cfg.code_rate);
    if (status != NR_LDPC_SUCCESS) return status;

    // Match the single-TB encoder override path. The PDSCH processor computes
    // the exact segmenter shape on CPU; batching must preserve that shape.
    if (cfg->tb_cfg.base_graph > 0) {
        handle->tb_cfg.ldpc_cfg.base_graph = cfg->tb_cfg.base_graph;
    }
    if (cfg->tb_cfg.num_code_blocks > 0) {
        handle->tb_cfg.num_code_blocks = cfg->tb_cfg.num_code_blocks;
        handle->tb_cfg.cb_crc_bits = (cfg->tb_cfg.num_code_blocks > 1) ? NR_CB_CRC24B_BITS : 0;
    }
    if (cfg->tb_cfg.lifting_size > 0 || cfg->tb_cfg.nof_filler_bits > 0) {
        nr_ldpc_config_t* ldpc_cfg = &handle->tb_cfg.ldpc_cfg;
        int new_Z = (cfg->tb_cfg.lifting_size > 0) ? cfg->tb_cfg.lifting_size : ldpc_cfg->lifting_size;

        ldpc_cfg->lifting_size = new_Z;
        ldpc_cfg->lifting_set_index = nr_ldpc_get_lifting_set_index(new_Z);

        int Kb_full = (ldpc_cfg->base_graph == 1) ? NR_LDPC_BG1_INFO_NODES : NR_LDPC_BG2_INFO_NODES;
        int K_prime = Kb_full * new_Z;
        if (cfg->tb_cfg.nof_filler_bits > 0) {
            ldpc_cfg->num_filler_bits = cfg->tb_cfg.nof_filler_bits;
        }
        ldpc_cfg->num_info_bits = K_prime - ldpc_cfg->num_filler_bits;
        handle->tb_cfg.cb_size_bits = ldpc_cfg->num_info_bits;
        handle->tb_cfg.filler_bits = ldpc_cfg->num_filler_bits;

        int N = (ldpc_cfg->base_graph == 1) ?
                NR_LDPC_BG1_UNPUNCTURED_VARS * new_Z :
                NR_LDPC_BG2_UNPUNCTURED_VARS * new_Z;
        ldpc_cfg->num_codeword_bits = N;
        ldpc_cfg->num_parity_bits = N - K_prime;
        ldpc_cfg->max_parity_nodes = (ldpc_cfg->base_graph == 1) ?
                                      NR_LDPC_BG1_PARITY_NODES : NR_LDPC_BG2_PARITY_NODES;
    }

    status = ldpc_encoder_configure(handle->ldpc_enc, &handle->tb_cfg.ldpc_cfg);
    if (status != NR_LDPC_SUCCESS) return status;

    if (cfg->tb_cfg.E_short > 0 && cfg->tb_cfg.E_long > 0) {
        handle->nof_short_segments = cfg->tb_cfg.nof_short_segments;
        handle->E_short = cfg->tb_cfg.E_short;
        handle->E_long = cfg->tb_cfg.E_long;
    } else {
        int G = cfg->tb_cfg.num_allocated_res;
        int Q_m = cfg->tb_cfg.modulation_order;
        int nof_layers = cfg->tb_cfg.num_layers;
        int C = handle->tb_cfg.num_code_blocks;
        int total_symbols = G / Q_m;
        int symbols_per_layer = total_symbols / nof_layers;

        handle->nof_short_segments = C - (symbols_per_layer % C);
        int symbols_short = symbols_per_layer / C;
        int symbols_long = (symbols_per_layer + C - 1) / C;
        handle->E_short = symbols_short * nof_layers * Q_m;
        handle->E_long = symbols_long * nof_layers * Q_m;
    }

    // Preserve the legacy packed-byte batch encoder's uniform-E rate matcher.
    // The new symbol-batch path below uses E_short/E_long directly and does
    // not depend on this rate matcher.
    int rm_bits_uniform = cfg->tb_cfg.num_allocated_res / handle->tb_cfg.num_code_blocks;
    nr_rate_match_config_t rm_cfg = {
        .E = rm_bits_uniform,
        .Q_m = cfg->tb_cfg.modulation_order,
        .rv = cfg->tb_cfg.redundancy_version,
        .N_cb = 0,  // Will be set automatically
        .k0 = 0,
        .limited_buffer = false
    };
    status = rate_matcher_configure_tx(handle->rate_matcher, &handle->tb_cfg.ldpc_cfg, &rm_cfg);
    if (status != NR_LDPC_SUCCESS) return status;

    // Configure scrambler (if enabled)
    if (cfg->tb_cfg.enable_scrambling) {
        nr_scrambling_config_t scr_cfg = {
            .n_RNTI = cfg->tb_cfg.n_RNTI,
            .n_ID = cfg->tb_cfg.n_ID,
            .q = cfg->tb_cfg.q
        };
        status = scrambler_configure(handle->scrambler, &scr_cfg);
        if (status != NR_LDPC_SUCCESS) return status;
    }

    // Calculate sizes
    handle->cbs_per_tb = handle->tb_cfg.num_code_blocks;
    handle->tb_input_bytes = (cfg->tb_cfg.tb_size_bits + 7) / 8;
    handle->tb_with_crc_bytes = (cfg->tb_cfg.tb_size_bits + handle->tb_cfg.tb_crc_bits + 7) / 8;
    handle->output_bits_per_tb = cfg->tb_cfg.num_allocated_res;
    handle->output_bytes_per_tb = (handle->output_bits_per_tb + 7) / 8;

    int max_tbs = cfg->max_batch_size;
    int max_total_cbs = max_tbs * handle->cbs_per_tb;

    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);
    int rm_words = ((rm_bits_uniform > handle->E_long ? rm_bits_uniform : handle->E_long) + 31) / 32;

    // Allocate buffers for max batch size
    if (handle->d_tbs_with_crc) cudaFree(handle->d_tbs_with_crc);
    if (handle->d_cb_bits) cudaFree(handle->d_cb_bits);
    if (handle->d_encoded_bits) cudaFree(handle->d_encoded_bits);
    if (handle->d_rate_matched) cudaFree(handle->d_rate_matched);
    if (handle->d_crc_results) cudaFree(handle->d_crc_results);

    cudaMalloc(&handle->d_tbs_with_crc, max_tbs * handle->tb_with_crc_bytes);
    cudaMalloc(&handle->d_cb_bits, max_total_cbs * cb_words * sizeof(uint32_t));
    cudaMalloc(&handle->d_encoded_bits, max_total_cbs * encoded_words * sizeof(uint32_t));
    cudaMalloc(&handle->d_rate_matched, max_total_cbs * rm_words * sizeof(uint32_t));
    cudaMalloc(&handle->d_crc_results, max_tbs * sizeof(uint32_t));

    return NR_LDPC_SUCCESS;
}

nr_ldpc_status_t tb_batch_encoder_encode(tb_batch_encoder_handle_t handle,
                                          const uint8_t* d_tb_inputs,
                                          uint8_t* d_outputs,
                                          int num_tbs,
                                          cudaStream_t stream) {
    if (!handle || !d_tb_inputs || !d_outputs || num_tbs <= 0) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (num_tbs > handle->max_batch_size) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    int total_cbs = num_tbs * handle->cbs_per_tb;
    int tb_size_bits = handle->config.tb_cfg.tb_size_bits;
    int tb_with_crc_bits = tb_size_bits + handle->tb_cfg.tb_crc_bits;

    // Step 1: Copy all TBs to working buffer (with CRC space)
    // Use cudaMemcpy2D for efficient batched copy instead of per-TB loop
    if (handle->tb_input_bytes == handle->tb_with_crc_bytes) {
        // No CRC padding needed - single contiguous copy
        cudaMemcpyAsync(handle->d_tbs_with_crc, d_tb_inputs,
                        num_tbs * handle->tb_input_bytes,
                        cudaMemcpyDeviceToDevice, stream);
    } else {
        // Use 2D memcpy for strided copy with CRC padding
        // Zero the entire destination first (one call instead of num_tbs calls)
        cudaMemsetAsync(handle->d_tbs_with_crc, 0,
                        num_tbs * handle->tb_with_crc_bytes, stream);
        // Then copy TBs with 2D memcpy
        cudaMemcpy2DAsync(handle->d_tbs_with_crc,              // dst
                          handle->tb_with_crc_bytes,           // dpitch
                          d_tb_inputs,                         // src
                          handle->tb_input_bytes,              // spitch
                          handle->tb_input_bytes,              // width
                          num_tbs,                             // height
                          cudaMemcpyDeviceToDevice, stream);
    }

    // Step 2: Batch parallel CRC compute + attach.
    nr_ldpc_status_t crc_status = crc24a_compute_batch(handle->d_tbs_with_crc,
                                                       handle->d_crc_results,
                                                       num_tbs,
                                                       tb_size_bits,
                                                       handle->tb_with_crc_bytes,
                                                       stream);
    if (crc_status != NR_LDPC_SUCCESS) {
        return crc_status;
    }
    batch_crc24a_attach_kernel<<<num_tbs, 1, 0, stream>>>(
        handle->d_tbs_with_crc,
        handle->d_crc_results,
        tb_size_bits,
        handle->tb_with_crc_bytes);

    // Step 3: Batch segmentation (ALL CBs from ALL TBs in ONE kernel!)
    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_stride_words = (ldpc_input_bits + 31) / 32;
    batch_segment_tb_kernel<<<total_cbs, 256, 0, stream>>>(
        handle->d_tbs_with_crc, handle->d_cb_bits,
        tb_with_crc_bits,
        handle->tb_with_crc_bytes,
        handle->tb_cfg.cb_size_bits,
        handle->cbs_per_tb,
        cb_stride_words,
        handle->tb_cfg.cb_crc_bits);

    // Step 4: LDPC encoding (ALL CBs in ONE call!)
    ldpc_encoder_encode_batch(handle->ldpc_enc,
                               handle->d_cb_bits, handle->d_encoded_bits,
                               total_cbs, stream);

    // Step 5: Rate matching (ALL CBs in ONE call!)
    rate_matcher_match_batch(handle->rate_matcher,
                              handle->d_encoded_bits,
                              handle->d_rate_matched,
                              total_cbs,
                              stream);

    // Step 6: Interleave + scramble + pack (ALL output in ONE kernel!)
    int Q_m = handle->config.tb_cfg.modulation_order;
    int total_bits = num_tbs * handle->output_bits_per_tb;
    int rm_bits = handle->config.tb_cfg.num_allocated_res / handle->cbs_per_tb;
    int rm_words = (rm_bits + 31) / 32;
    int output_bytes = num_tbs * handle->output_bytes_per_tb;

    if (handle->config.tb_cfg.enable_scrambling && Q_m >= 2) {
        // Generate scrambling sequence for all bits
        nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, total_bits, stream);
        if (scr_status != NR_LDPC_SUCCESS) return scr_status;
        const uint32_t* d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);

        int num_words = (output_bytes + 3) / 4;
        int block_size = 256;
        int num_blocks = (num_words + block_size - 1) / block_size;

        batch_interleave_scramble_pack_kernel<<<num_blocks, block_size, 0, stream>>>(
            handle->d_rate_matched,
            d_scramble_seq,
            d_outputs,
            rm_bits,
            rm_words,
            total_cbs,
            Q_m,
            total_bits,
            output_bytes);
    }

    return NR_LDPC_SUCCESS;
}

static nr_ldpc_status_t tb_batch_encoder_encode_to_symbols_int8_uncaptured(tb_batch_encoder_handle_t handle,
                                                                            const uint8_t* d_tb_inputs,
                                                                            int8_t* d_symbols_int8,
                                                                            int num_tbs,
                                                                            cudaStream_t stream,
                                                                            bool timing_enabled) {
    if (!handle || !d_tb_inputs || !d_symbols_int8 || num_tbs <= 0) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (num_tbs > handle->max_batch_size) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (!handle->config.tb_cfg.enable_scrambling || handle->tb_cfg.tb_crc_bits != NR_TB_CRC24A_BITS) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    cudaEvent_t ev_start = nullptr;
    cudaEvent_t ev_crc = nullptr;
    cudaEvent_t ev_segment = nullptr;
    cudaEvent_t ev_scramble = nullptr;
    cudaEvent_t ev_ldpc = nullptr;
    cudaEvent_t ev_fused = nullptr;
    if (timing_enabled) {
        cudaEventCreate(&ev_start);
        cudaEventCreate(&ev_crc);
        cudaEventCreate(&ev_segment);
        cudaEventCreate(&ev_scramble);
        cudaEventCreate(&ev_ldpc);
        cudaEventCreate(&ev_fused);
        cudaEventRecord(ev_start, stream);
    }
    auto destroy_timing_events = [&]() {
        if (!timing_enabled) {
            return;
        }
        if (ev_start) cudaEventDestroy(ev_start);
        if (ev_crc) cudaEventDestroy(ev_crc);
        if (ev_segment) cudaEventDestroy(ev_segment);
        if (ev_scramble) cudaEventDestroy(ev_scramble);
        if (ev_ldpc) cudaEventDestroy(ev_ldpc);
        if (ev_fused) cudaEventDestroy(ev_fused);
    };

    int total_cbs = num_tbs * handle->cbs_per_tb;
    int tb_size_bits = handle->config.tb_cfg.tb_size_bits;

    if (handle->tb_cfg.cb_crc_bits > 0) {
        init_tb_crc24b_table();
    }

    if (num_tbs >= 4) {
        nr_ldpc_status_t crc_status = crc24a_compute_batch(d_tb_inputs,
                                                           handle->d_crc_results,
                                                           num_tbs,
                                                           tb_size_bits,
                                                           handle->tb_input_bytes,
                                                           stream);
        if (crc_status != NR_LDPC_SUCCESS) {
            destroy_timing_events();
            return crc_status;
        }
    } else {
        for (int tb_idx = 0; tb_idx != num_tbs; ++tb_idx) {
            nr_ldpc_status_t crc_status = crc24a_compute(d_tb_inputs + tb_idx * handle->tb_input_bytes,
                                                         tb_size_bits,
                                                         handle->d_crc_results + tb_idx,
                                                         stream);
            if (crc_status != NR_LDPC_SUCCESS) {
                destroy_timing_events();
                return crc_status;
            }
        }
    }
    if (timing_enabled) {
        cudaEventRecord(ev_crc, stream);
    }

    int ldpc_input_bits = ldpc_encoder_get_input_bits(handle->ldpc_enc);
    int cb_words = (ldpc_input_bits + 31) / 32;
    batch_fused_tb_segment_crc_kernel<<<total_cbs, 256, 0, stream>>>(
        d_tb_inputs,
        handle->tb_input_bytes,
        handle->d_crc_results,
        handle->d_cb_bits,
        tb_size_bits,
        handle->tb_cfg.tb_crc_bits,
        ldpc_input_bits,
        handle->tb_cfg.cb_crc_bits,
        handle->cbs_per_tb,
        cb_words,
        handle->tb_cfg.ldpc_cfg.num_filler_bits);
    if (timing_enabled) {
        cudaEventRecord(ev_segment, stream);
    }

    int per_tb_bits = handle->nof_short_segments * handle->E_short +
                      (handle->cbs_per_tb - handle->nof_short_segments) * handle->E_long;
    if (per_tb_bits != handle->config.tb_cfg.num_allocated_res) {
        destroy_timing_events();
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    nr_ldpc_status_t scr_status = scrambler_generate_sequence(handle->scrambler, per_tb_bits, stream);
    if (scr_status != NR_LDPC_SUCCESS) {
        destroy_timing_events();
        return scr_status;
    }
    const uint32_t* d_scramble_seq = scrambler_get_sequence_ptr(handle->scrambler);
    if (timing_enabled) {
        cudaEventRecord(ev_scramble, stream);
    }

    ldpc_encoder_encode_batch(handle->ldpc_enc,
                              handle->d_cb_bits,
                              handle->d_encoded_bits,
                              total_cbs,
                              stream);
    if (timing_enabled) {
        cudaEventRecord(ev_ldpc, stream);
    }

    int Q_m = handle->config.tb_cfg.modulation_order;
    int Z = handle->tb_cfg.ldpc_cfg.lifting_size;
    int Kb = (handle->tb_cfg.ldpc_cfg.base_graph == 1) ? 22 : 10;
    int N_cols = (handle->tb_cfg.ldpc_cfg.base_graph == 1) ? 68 : 52;
    int N_full = N_cols * Z;
    int N_cb = N_full - 2 * Z;
    int F = handle->tb_cfg.ldpc_cfg.num_filler_bits;
    int Kd = Kb * Z - 2 * Z - F;
    int puncture_offset = 2 * Z;
    int k0 = rate_matcher_compute_k0(handle->tb_cfg.ldpc_cfg.base_graph,
                                     Z,
                                     handle->config.tb_cfg.redundancy_version,
                                     N_cb);
    int encoded_words = ldpc_encoder_get_output_words(handle->ldpc_enc);

    pdsch_fused_tx_config_t fused_cfg = {};
    fused_cfg.N_cb = N_cb;
    fused_cfg.N_full = N_full;
    fused_cfg.k0 = k0;
    fused_cfg.Kd = Kd;
    fused_cfg.F = F;
    fused_cfg.puncture_offset = puncture_offset;
    fused_cfg.encoded_stride = encoded_words;
    fused_cfg.nof_short = handle->nof_short_segments;
    fused_cfg.E_short = handle->E_short;
    fused_cfg.E_long = handle->E_long;
    fused_cfg.num_cbs = handle->cbs_per_tb;
    fused_cfg.mod_order = Q_m;
    fused_cfg.total_symbols = per_tb_bits / Q_m;

    int ret = pdsch_fused_encode_to_symbols_int8_precomputed_batch(
        handle->d_encoded_bits, d_scramble_seq, d_symbols_int8, &fused_cfg, num_tbs, stream);
    if (ret != 0) {
        destroy_timing_events();
        return NR_LDPC_ERROR_CUDA_FAILED;
    }
    if (timing_enabled) {
        cudaEventRecord(ev_fused, stream);
        cudaEventSynchronize(ev_fused);
        float crc_ms = 0.0F;
        float segment_ms = 0.0F;
        float scramble_ms = 0.0F;
        float ldpc_ms = 0.0F;
        float fused_ms = 0.0F;
        float total_ms = 0.0F;
        cudaEventElapsedTime(&crc_ms, ev_start, ev_crc);
        cudaEventElapsedTime(&segment_ms, ev_crc, ev_segment);
        cudaEventElapsedTime(&scramble_ms, ev_segment, ev_scramble);
        cudaEventElapsedTime(&ldpc_ms, ev_scramble, ev_ldpc);
        cudaEventElapsedTime(&fused_ms, ev_ldpc, ev_fused);
        cudaEventElapsedTime(&total_ms, ev_start, ev_fused);
        std::fprintf(stderr,
                     "CUDA PDSCH batch timing: tb_bits=%d batch_tbs=%d cbs=%d crc=%.1fus segment=%.1fus "
                     "scramble=%.1fus ldpc=%.1fus fused=%.1fus total=%.1fus\n",
                     tb_size_bits,
                     num_tbs,
                     total_cbs,
                     crc_ms * 1000.0F,
                     segment_ms * 1000.0F,
                     scramble_ms * 1000.0F,
                     ldpc_ms * 1000.0F,
                     fused_ms * 1000.0F,
                     total_ms * 1000.0F);
    }
    destroy_timing_events();

    return NR_LDPC_SUCCESS;
}

static tb_batch_symbol_graph_entry* find_symbol_graph_entry(tb_batch_encoder_ctx* handle,
                                                            const tb_batch_symbol_graph_key& key) {
    for (auto& entry : handle->symbol_graphs) {
        if (entry.exec != nullptr && entry.key == key) {
            return &entry;
        }
    }
    return nullptr;
}

static tb_batch_symbol_graph_entry* reserve_symbol_graph_entry(tb_batch_encoder_ctx* handle) {
    if (handle->symbol_graphs.size() < PDSCH_BATCH_SYMBOL_GRAPH_CACHE_LIMIT) {
        handle->symbol_graphs.push_back({});
        return &handle->symbol_graphs.back();
    }

    auto* victim = &handle->symbol_graphs.front();
    for (auto& entry : handle->symbol_graphs) {
        if (entry.use_counter < victim->use_counter) {
            victim = &entry;
        }
    }
    destroy_symbol_graph_entry(*victim);
    return victim;
}

static bool launch_cached_symbol_graph(tb_batch_encoder_ctx* handle, const tb_batch_symbol_graph_key& key) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    tb_batch_symbol_graph_entry* entry = find_symbol_graph_entry(handle, key);
    if (entry == nullptr) {
        return false;
    }

    if (cudaGraphLaunch(entry->exec, key.stream) == cudaSuccess) {
        entry->use_counter = ++handle->symbol_graph_use_counter;
        return true;
    }

    destroy_symbol_graph_entry(*entry);
    (void)cudaGetLastError();
    return false;
}

static bool should_capture_symbol_graph(tb_batch_encoder_ctx* handle, const tb_batch_symbol_graph_key& key) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    if (handle->symbol_graph_capture_failed) {
        return false;
    }
    if (handle->pending_symbol_graph_key_valid && handle->pending_symbol_graph_key == key) {
        return true;
    }

    handle->pending_symbol_graph_key = key;
    handle->pending_symbol_graph_key_valid = true;
    return false;
}

static void mark_symbol_graph_capture_failed(tb_batch_encoder_ctx* handle) {
    std::lock_guard<std::mutex> lock(handle->graph_mutex);
    handle->symbol_graph_capture_failed = true;
    handle->pending_symbol_graph_key_valid = false;
}

static nr_ldpc_status_t capture_and_launch_symbol_graph(tb_batch_encoder_ctx* handle,
                                                        const tb_batch_symbol_graph_key& key) {
    if (cudaStreamBeginCapture(key.stream, cudaStreamCaptureModeThreadLocal) != cudaSuccess) {
        (void)cudaGetLastError();
        mark_symbol_graph_capture_failed(handle);
        return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
            handle, key.d_tb_inputs, key.d_symbols_int8, key.num_tbs, key.stream, false);
    }

    nr_ldpc_status_t capture_status = tb_batch_encoder_encode_to_symbols_int8_uncaptured(
        handle, key.d_tb_inputs, key.d_symbols_int8, key.num_tbs, key.stream, false);

    cudaGraph_t captured_graph = nullptr;
    cudaError_t end_status = cudaStreamEndCapture(key.stream, &captured_graph);
    if (capture_status != NR_LDPC_SUCCESS || end_status != cudaSuccess || captured_graph == nullptr) {
        if (captured_graph != nullptr) {
            cudaGraphDestroy(captured_graph);
        }
        (void)cudaGetLastError();
        mark_symbol_graph_capture_failed(handle);
        return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
            handle, key.d_tb_inputs, key.d_symbols_int8, key.num_tbs, key.stream, false);
    }

    cudaGraphExec_t graph_exec = nullptr;
    if (cudaGraphInstantiate(&graph_exec, captured_graph, nullptr, nullptr, 0) != cudaSuccess) {
        cudaGraphDestroy(captured_graph);
        (void)cudaGetLastError();
        mark_symbol_graph_capture_failed(handle);
        return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
            handle, key.d_tb_inputs, key.d_symbols_int8, key.num_tbs, key.stream, false);
    }

    {
        std::lock_guard<std::mutex> lock(handle->graph_mutex);
        tb_batch_symbol_graph_entry* entry = reserve_symbol_graph_entry(handle);
        entry->key = key;
        entry->graph = captured_graph;
        entry->exec = graph_exec;
        entry->use_counter = ++handle->symbol_graph_use_counter;
        handle->pending_symbol_graph_key_valid = false;

        if (cudaGraphLaunch(entry->exec, key.stream) == cudaSuccess) {
            return NR_LDPC_SUCCESS;
        }

        destroy_symbol_graph_entry(*entry);
    }

    (void)cudaGetLastError();
    return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
        handle, key.d_tb_inputs, key.d_symbols_int8, key.num_tbs, key.stream, false);
}

nr_ldpc_status_t tb_batch_encoder_encode_to_symbols_int8(tb_batch_encoder_handle_t handle,
                                                          const uint8_t* d_tb_inputs,
                                                          int8_t* d_symbols_int8,
                                                          int num_tbs,
                                                          cudaStream_t stream) {
    if (!handle || !d_tb_inputs || !d_symbols_int8 || num_tbs <= 0) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }
    if (num_tbs > handle->max_batch_size) {
        return NR_LDPC_ERROR_INVALID_CONFIG;
    }

    static const bool timing_enabled = []() {
        const char* value = std::getenv("OCUDU_PDSCH_BATCH_TIMING");
        return value != nullptr && std::strcmp(value, "0") != 0;
    }();

    if (timing_enabled || !pdsch_batch_cuda_graphs_enabled() || stream == nullptr) {
        return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
            handle, d_tb_inputs, d_symbols_int8, num_tbs, stream, timing_enabled);
    }

    tb_batch_symbol_graph_key key = {};
    key.d_tb_inputs = d_tb_inputs;
    key.d_symbols_int8 = d_symbols_int8;
    key.stream = stream;
    key.num_tbs = num_tbs;

    if (launch_cached_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }

    if (!should_capture_symbol_graph(handle, key)) {
        return tb_batch_encoder_encode_to_symbols_int8_uncaptured(
            handle, d_tb_inputs, d_symbols_int8, num_tbs, stream, false);
    }

    std::lock_guard<std::mutex> capture_lock(pdsch_cuda_graph_capture_mutex());
    if (launch_cached_symbol_graph(handle, key)) {
        return NR_LDPC_SUCCESS;
    }
    return capture_and_launch_symbol_graph(handle, key);
}

int tb_batch_encoder_get_output_bits(tb_batch_encoder_handle_t handle) {
    return handle ? handle->output_bits_per_tb : 0;
}

int tb_batch_encoder_get_input_bits(tb_batch_encoder_handle_t handle) {
    return handle ? handle->config.tb_cfg.tb_size_bits : 0;
}

