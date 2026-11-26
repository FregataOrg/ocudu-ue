# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(PDXCH_PROCESSOR_SOURCES
        pdxch_processor_factories.cpp
        pdxch_processor_impl.cpp)

# The PDxCH modulation reaches the GPU only when the build has CUDA support.
if (ENABLE_CUDA)
    list(APPEND PDXCH_PROCESSOR_SOURCES pdxch_baseband_modulator_accelerator_cuda.cpp)
else (ENABLE_CUDA)
    list(APPEND PDXCH_PROCESSOR_SOURCES pdxch_baseband_modulator_accelerator_unavailable.cpp)
endif (ENABLE_CUDA)

add_library(ocudu_lower_phy_pdxch_processor STATIC ${PDXCH_PROCESSOR_SOURCES})
target_link_libraries(ocudu_lower_phy_pdxch_processor
        ocudu_instrumentation
        ocudu_lower_phy_modulation)
if (ENABLE_CUDA)
    target_link_libraries(ocudu_lower_phy_pdxch_processor ocudu_cuda_pdxch ocudu_cuda_adt CUDA::cudart)
endif (ENABLE_CUDA)