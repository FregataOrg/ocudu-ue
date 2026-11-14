# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

set_directory_properties(PROPERTIES LABELS "ru")

add_executable(ru_sdr_executor_mapper_test ru_sdr_executor_mapper_test.cpp)
target_link_libraries(ru_sdr_executor_mapper_test ocudu_ru_sdr ocudu_support GTest::gtest GTest::gtest_main)
add_test(ru_sdr_executor_mapper_test ru_sdr_executor_mapper_test)
