# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


set(SOURCES
        channel_equalizer_generic_impl.cpp
        equalization_factories.cpp)

add_library(ocudu_channel_equalizer STATIC ${SOURCES})
target_link_libraries(ocudu_channel_equalizer ocuduvec)

if (ENABLE_HWY AND HWY_FOUND)
    # The Highway equalizer selects the kernels of the best target that the CPU supports at run time. The kernels of
    # each Highway target are in their own source file, so they compile in parallel.
    set(HWY_EQUALIZER_SOURCES channel_equalizer_hwy_impl.cpp channel_equalizer_hwy_native.cpp)

    # The stack instrumentation of the address sanitizer makes the compilation of the unrolled kernels very slow, so
    # only the heap accesses are checked.
    set(HWY_EQUALIZER_OPTIONS "")
    if (ENABLE_ASAN AND (CMAKE_CXX_COMPILER_ID STREQUAL "GNU"))
        list(APPEND HWY_EQUALIZER_OPTIONS "--param=asan-stack=0")
    elseif (ENABLE_ASAN AND (CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
        list(APPEND HWY_EQUALIZER_OPTIONS "-mllvm" "-asan-stack=0")
    endif ()

    if (${CMAKE_SYSTEM_PROCESSOR} MATCHES "aarch64")
        # NEON, with the generic Armv8-A baseline.
        set(HWY_EQUALIZER_TARGET_SOURCES channel_equalizer_hwy_neon.cpp)
        set_source_files_properties(${HWY_EQUALIZER_TARGET_SOURCES} PROPERTIES COMPILE_OPTIONS
                "-mcpu=generic;${HWY_EQUALIZER_OPTIONS}")
    else (${CMAKE_SYSTEM_PROCESSOR} MATCHES "aarch64")
        # AVX2, AVX-512, Zen 4 and Sapphire Rapids, each file selects its Highway target.
        set(HWY_EQUALIZER_TARGET_SOURCES channel_equalizer_hwy_avx2.cpp
                channel_equalizer_hwy_avx512.cpp
                channel_equalizer_hwy_znver4.cpp
                channel_equalizer_hwy_sapphirerapids.cpp)
        # The -march=x86-64 baseline replaces the -march of the project, which is native by default, for two reasons:
        # - Highway adds the instructions of the target of the file to the baseline, it does not remove any. With a
        #   native baseline on an AVX-512 processor, the AVX2 kernels would contain AVX-512 instructions, and would crash
        #   on the AVX2 processors that select them.
        # - The files also compile inline functions and templates outside the kernels, such as those of the standard
        #   library. The linker keeps a single copy of each for the whole program, which may come from any of these
        #   files, so it must not contain the instructions of any Highway target.
        set_source_files_properties(${HWY_EQUALIZER_TARGET_SOURCES} PROPERTIES COMPILE_OPTIONS
                "-march=x86-64;${HWY_EQUALIZER_OPTIONS}")
    endif (${CMAKE_SYSTEM_PROCESSOR} MATCHES "aarch64")

    target_sources(ocudu_channel_equalizer PRIVATE ${HWY_EQUALIZER_SOURCES} ${HWY_EQUALIZER_TARGET_SOURCES})
    # The Highway headers are system headers, so the warnings of the project do not apply to them.
    target_include_directories(ocudu_channel_equalizer SYSTEM PRIVATE ${HWY_INCLUDE_DIRS})
    target_link_libraries(ocudu_channel_equalizer ${HWY_LIBRARIES})
    target_compile_definitions(ocudu_channel_equalizer PRIVATE OCUDU_HAS_HWY_EQUALIZER ${HWY_DEFINITIONS})
endif (ENABLE_HWY AND HWY_FOUND)

add_to_exported_libs(ocudu_channel_equalizer)
