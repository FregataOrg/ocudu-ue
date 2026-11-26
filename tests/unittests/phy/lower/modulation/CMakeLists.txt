# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set_directory_properties(PROPERTIES LABELS "phy")

add_executable(ofdm_modulator_unittest ofdm_modulator_unittest.cpp)
target_include_directories(ofdm_modulator_unittest PRIVATE ${CMAKE_SOURCE_DIR}/tests/test_doubles/utils)
target_link_libraries(ofdm_modulator_unittest ocudulog ocudu_lower_phy_modulation GTest::gtest GTest::gtest_main)
add_test(ofdm_modulator_unittest ofdm_modulator_unittest)

add_executable(ofdm_demodulator_unittest ofdm_demodulator_unittest.cpp)
target_include_directories(ofdm_demodulator_unittest PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_link_libraries(ofdm_demodulator_unittest ocudulog ocudu_lower_phy_modulation GTest::gtest ocudu_gtest_main)
add_test(ofdm_demodulator_unittest ofdm_demodulator_unittest)

add_executable(ofdm_demodulator_pool_unittest ofdm_demodulator_pool_unittest.cpp)
target_include_directories(ofdm_demodulator_pool_unittest PRIVATE ${CMAKE_SOURCE_DIR}/lib)
target_link_libraries(ofdm_demodulator_pool_unittest ocudulog ocudu_lower_phy_modulation GTest::gtest ocudu_gtest_main)
add_test(ofdm_demodulator_pool_unittest ofdm_demodulator_pool_unittest)

if (ENABLE_CUDA)
    add_executable(ofdm_prach_demodulator_cuda_test ofdm_prach_demodulator_cuda_test.cpp)
    target_include_directories(ofdm_prach_demodulator_cuda_test PRIVATE ${CMAKE_SOURCE_DIR}/lib)
    target_link_libraries(ofdm_prach_demodulator_cuda_test
            ocudulog
            ocudu_lower_phy_modulation
            ocudu_phy_support
            ocudu_dft
            GTest::gtest
            GTest::gtest_main)
    add_cuda_test(ofdm_prach_demodulator_cuda_test ofdm_prach_demodulator_cuda_test)
endif (ENABLE_CUDA)
