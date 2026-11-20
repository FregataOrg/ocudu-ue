# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_executable(ofdm_prach_demodulator_kernel_test ofdm_prach_demodulator_kernel_test.cpp)
target_link_libraries(ofdm_prach_demodulator_kernel_test
        ocudu_cuda_lower_modulation
        ocudu_cuda_adt
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(ofdm_prach_demodulator_kernel_test ofdm_prach_demodulator_kernel_test)

add_executable(ofdm_symbol_demodulator_kernel_test ofdm_symbol_demodulator_kernel_test.cpp)
target_link_libraries(ofdm_symbol_demodulator_kernel_test
        ocudu_cuda_lower_modulation
        ocudu_cuda_adt
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(ofdm_symbol_demodulator_kernel_test ofdm_symbol_demodulator_kernel_test)
