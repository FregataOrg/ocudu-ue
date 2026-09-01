# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.


add_definitions(-DUWS_NO_ZLIB)

set(SOURCES
        application.cpp
        base_application.cpp)

add_library(ocudu_base_application_service STATIC ${SOURCES})
target_include_directories(ocudu_base_application_service PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(ocudu_base_application_service PRIVATE ocudu_versioning ocudu_yaml_util ocudu_config_app_helpers)
