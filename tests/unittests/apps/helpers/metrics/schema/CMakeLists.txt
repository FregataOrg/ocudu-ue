# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

add_executable(metrics_schema_test
        conformance_metrics.cpp
        metrics_schema_conformance_test.cpp)
target_include_directories(metrics_schema_test PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/apps/helpers/metrics)
target_compile_definitions(metrics_schema_test PRIVATE
        ARTIFACTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/artifacts")
target_link_libraries(metrics_schema_test PRIVATE
        ocudu_metrics_schema
        ocudu_support
        GTest::gtest
        GTest::gtest_main)
gtest_discover_tests(metrics_schema_test)
