# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_executable(pdxch_baseband_modulator_kernel_test pdxch_baseband_modulator_kernel_test.cpp)
target_link_libraries(pdxch_baseband_modulator_kernel_test
        ocudu_cuda_pdxch
        ocudu_cuda_adt
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(pdxch_baseband_modulator_kernel_test pdxch_baseband_modulator_kernel_test)
