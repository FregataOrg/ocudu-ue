# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(LOWER_PHY_MODULATION_SOURCES
        modulation_factories.cpp
        ofdm_modulator_impl.cpp
        ofdm_demodulator_impl.cpp
        ofdm_prach_demodulator_impl.cpp)

# The PRACH demodulation reaches the GPU only when the build has CUDA support.
if (ENABLE_CUDA)
    list(APPEND LOWER_PHY_MODULATION_SOURCES ofdm_prach_demodulator_cuda.cpp)
else (ENABLE_CUDA)
    list(APPEND LOWER_PHY_MODULATION_SOURCES ofdm_prach_demodulator_unavailable.cpp)
endif (ENABLE_CUDA)

add_library(ocudu_lower_phy_modulation STATIC ${LOWER_PHY_MODULATION_SOURCES})
target_link_libraries(ocudu_lower_phy_modulation ocuduvec ocudu_ran ocudu_support)
if (ENABLE_CUDA)
    target_link_libraries(ocudu_lower_phy_modulation ocudu_cuda_lower_modulation ocudu_cuda_adt CUDA::cudart)
endif (ENABLE_CUDA)
