# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Only console_metric_sections.cpp is under test. Compiling it directly rather than linking the service
# keeps the console out of a target that has no use for it: the library also carries
# console_metrics_service.cpp, which pulls in the command line.
add_executable(console_metric_sections_test
        console_metric_sections_test.cpp
        ${CMAKE_SOURCE_DIR}/apps/services/console_metrics/console_metric_sections.cpp)
target_include_directories(console_metric_sections_test PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(console_metric_sections_test
        fmt
        gtest
        gtest_main)
add_test(console_metric_sections_test console_metric_sections_test)
