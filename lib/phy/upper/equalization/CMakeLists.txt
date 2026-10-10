# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(SOURCES
        channel_equalizer_generic_impl.cpp
        equalization_factories.cpp)

if (TARGET Eigen3::Eigen)
    list(APPEND SOURCES channel_equalizer_eigen_impl.cpp)
endif (TARGET Eigen3::Eigen)

add_library(ocudu_channel_equalizer STATIC ${SOURCES})
target_link_libraries(ocudu_channel_equalizer ocuduvec)

if (TARGET Eigen3::Eigen)
    target_link_libraries(ocudu_channel_equalizer Eigen3::Eigen)
    target_compile_definitions(ocudu_channel_equalizer PRIVATE OCUDU_HAS_EIGEN_EQUALIZER)
endif (TARGET Eigen3::Eigen)

add_to_exported_libs(ocudu_channel_equalizer)
