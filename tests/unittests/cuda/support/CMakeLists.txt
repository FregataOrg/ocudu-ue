# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI


add_executable(vkfft_kernel_cache_test vkfft_kernel_cache_test.cpp)
target_link_libraries(vkfft_kernel_cache_test ocudu_cuda_support ocudulog gtest gtest_main)

# The cache is file handling, so the test drives no device and takes no device lock. It carries the
# label of the other CUDA tests so that it runs with them.
add_test(vkfft_kernel_cache_test vkfft_kernel_cache_test)
set_tests_properties(vkfft_kernel_cache_test PROPERTIES LABELS "cuda")
