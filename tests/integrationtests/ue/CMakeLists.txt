# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

add_executable(ue_gnb_loopback_stress ue_gnb_loopback_stress.cpp)
target_include_directories(ue_gnb_loopback_stress PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(ue_gnb_loopback_stress PRIVATE ocudu_ue_pdcp ocudu_ue_rlc security_test_doubles)
add_dependencies(ue_all ue_gnb_loopback_stress)
