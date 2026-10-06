# SPDX-FileCopyrightText: Copyright (C) 2021-2026 DeepSig Inc
# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


add_executable(uci_kernels_test uci_kernels_test.cpp)
target_link_libraries(uci_kernels_test
        ocudu_cuda_uci
        ocudu_cuda_adt
        ocudu_polar
        ocudu_channel_coding
        ocudulog
        gtest
        gtest_main)
add_cuda_test(uci_kernels_test uci_kernels_test)
