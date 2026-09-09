# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

add_executable(slot_point_extender_adaptor_test slot_point_extender_adaptor_test.cpp)
target_include_directories(slot_point_extender_adaptor_test PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(slot_point_extender_adaptor_test ocudu_support GTest::gtest ocudu_gtest_main)
add_test(slot_point_extender_adaptor_test slot_point_extender_adaptor_test)
