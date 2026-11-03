# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Finds libbladeRF.
#
# Set BLADERF_DIR (CMake variable or environment variable) to the libbladeRF installation prefix to use a specific
# installation. That prefix is searched before the system paths.

set(BLADERF_DIR "$ENV{BLADERF_DIR}" CACHE PATH "libbladeRF installation prefix")

if(NOT BladeRF_FOUND)
    if(BLADERF_DIR)
        # Only the given prefix is searched.
        find_path(BladeRF_INCLUDE_DIRS
                NAMES libbladeRF.h
                PATHS ${BLADERF_DIR}/include
                NO_DEFAULT_PATH)
        find_library(BladeRF_LIBRARIES
                NAMES bladeRF
                PATHS ${BLADERF_DIR}/lib ${BLADERF_DIR}/lib64
                NO_DEFAULT_PATH)
        set(_bladerf_pc_file "${BLADERF_DIR}/lib/pkgconfig/libbladeRF.pc")
        if(EXISTS "${_bladerf_pc_file}")
            file(STRINGS "${_bladerf_pc_file}" _bladerf_pc_version REGEX "^Version:")
            string(REGEX REPLACE "^Version:[ \t]*" "" BladeRF_VERSION "${_bladerf_pc_version}")
        endif()
        unset(_bladerf_pc_file)
        unset(_bladerf_pc_version)
    else()
        find_package(PkgConfig QUIET)
        if(PKG_CONFIG_FOUND)
            pkg_check_modules(BladeRF_PKG QUIET libbladeRF)
        endif()

        find_path(BladeRF_INCLUDE_DIRS
                NAMES libbladeRF.h
                HINTS ${BladeRF_PKG_INCLUDE_DIRS}
                PATHS /usr/include /usr/local/include)

        find_library(BladeRF_LIBRARIES
                NAMES bladeRF
                HINTS ${BladeRF_PKG_LIBRARY_DIRS}
                PATHS /usr/lib /usr/local/lib /usr/lib/x86_64-linux-gnu /usr/lib/aarch64-linux-gnu)

        if(BladeRF_PKG_VERSION)
            set(BladeRF_VERSION ${BladeRF_PKG_VERSION})
        endif()
    endif()

    message(STATUS "BladeRF LIBRARIES " ${BladeRF_LIBRARIES})
    message(STATUS "BladeRF INCLUDE DIRS " ${BladeRF_INCLUDE_DIRS})
    message(STATUS "BladeRF VERSION " ${BladeRF_VERSION})

    include(FindPackageHandleStandardArgs)
    find_package_handle_standard_args(BladeRF DEFAULT_MSG BladeRF_LIBRARIES BladeRF_INCLUDE_DIRS)
    mark_as_advanced(BladeRF_LIBRARIES BladeRF_INCLUDE_DIRS)
endif(NOT BladeRF_FOUND)
