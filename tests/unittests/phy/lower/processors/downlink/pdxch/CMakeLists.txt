# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


add_executable(pdxch_processor_test pdxch_processor_test.cpp)
target_include_directories(pdxch_processor_test PRIVATE ${CMAKE_SOURCE_DIR}/tests/test_doubles/utils)
target_link_libraries(pdxch_processor_test ocudu_lower_phy_pdxch_processor ocudulog GTest::gtest GTest::gtest_main)
add_test(pdxch_processor_test pdxch_processor_test)

if (ENABLE_CUDA)
    add_executable(pdxch_processor_cuda_test pdxch_processor_cuda_test.cpp)
    target_include_directories(pdxch_processor_cuda_test PRIVATE ${CMAKE_SOURCE_DIR}/tests/test_doubles/utils ${CMAKE_SOURCE_DIR}/lib)
    target_link_libraries(pdxch_processor_cuda_test
            ocudu_lower_phy_pdxch_processor
            ocudu_lower_phy_modulation
            ocudu_phy_support
            ocudu_dft
            ocudulog
            GTest::gtest
            GTest::gtest_main)
    add_cuda_test(pdxch_processor_cuda_test pdxch_processor_cuda_test)
endif (ENABLE_CUDA)
