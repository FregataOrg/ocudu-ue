# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_executable(polar_encoder_kernel_test polar_encoder_kernel_test.cpp)
target_link_libraries(polar_encoder_kernel_test
        ocudu_cuda_polar
        ocudu_cuda_adt
        ocudu_channel_coding
        ocudu_polar
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(polar_encoder_kernel_test polar_encoder_kernel_test)

add_executable(polar_decoder_kernel_test polar_decoder_kernel_test.cpp)
target_link_libraries(polar_decoder_kernel_test
        ocudu_cuda_polar
        ocudu_cuda_adt
        ocudu_channel_coding
        ocudu_polar
        ocudulog
        GTest::gtest
        GTest::gtest_main)
add_cuda_test(polar_decoder_kernel_test polar_decoder_kernel_test)
