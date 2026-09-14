# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

set(SOURCES
        du_high/mac_schema.cpp
        du_high/scheduler_schema.cpp
        json_renderer.cpp
        log_renderer.cpp
        metric_schema.cpp
        schema_registry.cpp)

add_library(ocudu_metrics_schema STATIC ${SOURCES})
target_include_directories(ocudu_metrics_schema PRIVATE ${CMAKE_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/apps/helpers/metrics)
