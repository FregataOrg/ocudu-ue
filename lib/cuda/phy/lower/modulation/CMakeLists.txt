# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

add_library(ocudu_cuda_lower_modulation ofdm_prach_demodulator.cu ofdm_symbol_demodulator.cu)

# VkFFT selects its backend at compile time and has no default; 1 is the CUDA backend
target_compile_definitions(ocudu_cuda_lower_modulation PRIVATE VKFFT_BACKEND=1)
target_include_directories(ocudu_cuda_lower_modulation PRIVATE ${VkFFT_INCLUDE_DIRS})

# The transform plan is built through the CUDA driver API, which VkFFT takes a device handle from,
# and VkFFT compiles the transform for the target GPU at run time through NVRTC
target_link_libraries(ocudu_cuda_lower_modulation ocudu_cuda_adt ocudu_support CUDA::cudart CUDA::cuda_driver CUDA::nvrtc)

add_to_exported_libs(ocudu_cuda_lower_modulation)
