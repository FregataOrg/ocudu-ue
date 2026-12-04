# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

set_directory_properties(PROPERTIES LABELS "ue;ue_support")

add_executable(ue_version_test ue_version_test.cpp)
target_link_libraries(ue_version_test ocudu_ue_support ocudu_versioning GTest::gtest GTest::gtest_main)
target_include_directories(ue_version_test PRIVATE ${CMAKE_SOURCE_DIR})
gtest_discover_tests(ue_version_test)
add_dependencies(ue_all ue_version_test)
