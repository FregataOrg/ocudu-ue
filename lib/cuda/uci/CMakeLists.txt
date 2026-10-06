# SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(SOURCES
        polar.cu
        pusch_sch_llr_compactor.cu
        pusch_uci_short_block_decoder.cu)

add_library(ocudu_cuda_uci ${SOURCES})

target_include_directories(ocudu_cuda_uci PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# ocudu_cuda_pdsch is linked for the status enum in nr_ldpc_defs.h and the error checking macros
# in ercheck.cuh, which the 2 directories share. No kernel of the downlink chain is called here.
target_link_libraries(ocudu_cuda_uci ocudu_cuda_pdsch ocudu_cuda_adt ocudu_support CUDA::cudart)

add_to_exported_libs(ocudu_cuda_uci)
