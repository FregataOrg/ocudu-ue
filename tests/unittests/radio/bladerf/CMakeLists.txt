# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

add_executable(radio_bladerf_test radio_bladerf_test.cpp)
target_include_directories(radio_bladerf_test PRIVATE ${CMAKE_SOURCE_DIR}/lib/radio/bladerf)
target_link_libraries(radio_bladerf_test ocudu_radio_bladerf ocudu_support GTest::gtest GTest::gtest_main)
add_test(radio_bladerf_test radio_bladerf_test)
