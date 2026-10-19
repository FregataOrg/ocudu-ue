# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

# metric sections: the lightweight end of the metrics framework. A component
# declares what its metrics are called and how to read them, and gets a report
# command and an in-place watch without writing a metrics set, a producer or a
# consumer of its own.
#
# Laid out as the other metrics-producing application services are: metrics/
# holds the set, producer and consumers, commands/ holds what reads them.
set(SOURCES
        console_metric_sections.cpp
        console_metrics_service.cpp)

add_library(ocudu_console_metrics_app_service STATIC ${SOURCES})
target_include_directories(ocudu_console_metrics_app_service PRIVATE ${CMAKE_SOURCE_DIR})
target_link_libraries(ocudu_console_metrics_app_service PRIVATE ocudu_cmdline_app_service)
