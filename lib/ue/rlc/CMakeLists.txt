# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_library(ocudu_ue_rlc STATIC ue_rlc_factory.cpp)
target_include_directories(ocudu_ue_rlc PRIVATE ${CMAKE_SOURCE_DIR}/lib/rlc)
target_link_libraries(ocudu_ue_rlc PUBLIC ocudu_ue_l2_base)
add_dependencies(ue_all ocudu_ue_rlc)
