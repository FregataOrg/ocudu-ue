# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_executable(pusch_sch_llr_compactor_kernel_test pusch_sch_llr_compactor_kernel_test.cpp)
target_link_libraries(pusch_sch_llr_compactor_kernel_test
        ocudu_cuda_pusch
        ocudu_cuda_adt
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(pusch_sch_llr_compactor_kernel_test pusch_sch_llr_compactor_kernel_test)
