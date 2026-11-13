# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Finds libbladeRF.
#
# Set BLADERF_DIR (CMake variable or environment variable) to the libbladeRF installation prefix to use a specific
# installation. Only that prefix is searched when it is set.
#
# Defines BladeRF_FOUND, BladeRF_INCLUDE_DIRS, BladeRF_LIBRARIES and BladeRF_VERSION.

if(NOT DEFINED BLADERF_DIR AND DEFINED ENV{BLADERF_DIR})
    set(BLADERF_DIR "$ENV{BLADERF_DIR}")
endif()
set(BLADERF_DIR "${BLADERF_DIR}" CACHE PATH "libbladeRF installation prefix")

# Search again when the prefix changes, since the search results are cached.
if(NOT "${BLADERF_DIR}" STREQUAL "${_BladeRF_LAST_DIR}")
    unset(BladeRF_INCLUDE_DIRS CACHE)
    unset(BladeRF_LIBRARIES CACHE)
    set(_BladeRF_LAST_DIR "${BLADERF_DIR}" CACHE INTERNAL "libbladeRF prefix of the last search")
endif()

unset(BladeRF_VERSION)
if(BLADERF_DIR)
    find_path(BladeRF_INCLUDE_DIRS
            NAMES libbladeRF.h
            PATHS ${BLADERF_DIR}/include
            NO_DEFAULT_PATH)
    find_library(BladeRF_LIBRARIES
            NAMES bladeRF
            PATHS ${BLADERF_DIR}/lib ${BLADERF_DIR}/lib64
            NO_DEFAULT_PATH)
    foreach(_bladerf_pc_file "${BLADERF_DIR}/lib/pkgconfig/libbladeRF.pc" "${BLADERF_DIR}/lib64/pkgconfig/libbladeRF.pc")
        if(NOT BladeRF_VERSION AND EXISTS "${_bladerf_pc_file}")
            file(STRINGS "${_bladerf_pc_file}" _bladerf_pc_version REGEX "^Version:")
            string(REGEX REPLACE "^Version:[ \t]*" "" BladeRF_VERSION "${_bladerf_pc_version}")
        endif()
    endforeach()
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

# Without pkg-config information, the API version in the header provides the version.
if(NOT BladeRF_VERSION AND BladeRF_INCLUDE_DIRS)
    file(STRINGS "${BladeRF_INCLUDE_DIRS}/libbladeRF.h" _bladerf_api_version
            REGEX "^#define[ \t]+LIBBLADERF_API_VERSION[ \t]+\\(0x[0-9a-fA-F]+\\)")
    if(_bladerf_api_version MATCHES "0x([0-9a-fA-F][0-9a-fA-F])([0-9a-fA-F][0-9a-fA-F])([0-9a-fA-F][0-9a-fA-F])")
        math(EXPR _bladerf_major "0x${CMAKE_MATCH_1}")
        math(EXPR _bladerf_minor "0x${CMAKE_MATCH_2}")
        math(EXPR _bladerf_patch "0x${CMAKE_MATCH_3}")
        set(BladeRF_VERSION "${_bladerf_major}.${_bladerf_minor}.${_bladerf_patch}")
    endif()
    unset(_bladerf_api_version)
    unset(_bladerf_major)
    unset(_bladerf_minor)
    unset(_bladerf_patch)
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(BladeRF
        REQUIRED_VARS BladeRF_LIBRARIES BladeRF_INCLUDE_DIRS
        VERSION_VAR BladeRF_VERSION)
mark_as_advanced(BladeRF_LIBRARIES BladeRF_INCLUDE_DIRS)
