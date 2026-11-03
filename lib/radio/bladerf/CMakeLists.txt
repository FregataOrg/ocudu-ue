# SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

set(SOURCES_bladerf
        radio_config_bladerf_validator.cpp
        radio_factory_bladerf_impl.cpp
        radio_session_bladerf_impl.cpp
        radio_bladerf_rx_stream.cpp
        radio_bladerf_tx_stream.cpp
        radio_bladerf_sample_conversion.cpp
        radio_bladerf_device_args.cpp)
add_library(ocudu_radio_bladerf STATIC ${SOURCES_bladerf})

target_include_directories(ocudu_radio_bladerf SYSTEM PRIVATE ${BladeRF_INCLUDE_DIRS})
target_link_libraries(ocudu_radio_bladerf
        ${BladeRF_LIBRARIES}
        ocudulog
        ocuduvec)

install(TARGETS ocudu_radio_bladerf EXPORT ocudu_export)
