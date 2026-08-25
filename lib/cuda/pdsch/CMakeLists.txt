# SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(SOURCES
        crc.cu
        ldpc_encoder_flexible.cu
        modulation.cu
        nr_constants.cu
        pdsch_fused.cu
        rate_matching.cu
        scrambling.cu
        transport_block_encode.cu)

add_library(ocudu_cuda_pdsch ${SOURCES})

target_include_directories(ocudu_cuda_pdsch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(ocudu_cuda_pdsch ocudu_cuda_adt ocudu_support CUDA::cudart)

add_to_exported_libs(ocudu_cuda_pdsch)
