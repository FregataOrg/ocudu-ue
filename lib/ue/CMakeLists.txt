# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

# The top-level CMakeLists.txt skips RealtimeSanitizer silently when the compiler lacks it; a UE build stops instead.
if (ENABLE_RTSAN AND NOT HAVE_RTSAN)
    message(FATAL_ERROR "ENABLE_RTSAN is ON but ${CMAKE_CXX_COMPILER} does not accept -fsanitize=realtime "
                        "(clang 20 or newer is needed)")
endif ()

add_library(ocudu_ue_l2_base INTERFACE)
target_link_libraries(ocudu_ue_l2_base INTERFACE
    ocudu_support
    ocudulog
    ocudu_security
    ocudu_pdcp
    ocudu_rlc
    rrc_nr_asn1
    asn1_utils
    ocudu_pcap)

function(ue_check_l2_base_link_closure)
    set(pending ocudu_ue_l2_base)
    set(visited "")
    while (pending)
        list(POP_FRONT pending target)
        if (NOT TARGET "${target}" OR target IN_LIST visited)
            continue()
        endif ()
        if (target MATCHES "^ocudu_(du|cu|sched|mac|f1ap|e1ap|ngap)(_|$)")
            message(FATAL_ERROR "ocudu_ue_l2_base link closure contains forbidden target '${target}'")
        endif ()
        get_target_property(aliased_target "${target}" ALIASED_TARGET)
        if (aliased_target)
            list(APPEND pending "${aliased_target}")
            continue()
        endif ()
        list(APPEND visited "${target}")
        foreach (property LINK_LIBRARIES INTERFACE_LINK_LIBRARIES INTERFACE_LINK_LIBRARIES_DIRECT)
            get_property(links TARGET "${target}" PROPERTY "${property}")
            foreach (link IN LISTS links)
                # A wrapper around one literal link item cannot compute a new dependency.
                if (link MATCHES "^\\$<(LINK_ONLY|BUILD_INTERFACE|INSTALL_INTERFACE):([^$<>;]+)>$")
                    set(link "${CMAKE_MATCH_2}")
                elseif (link MATCHES "\\$<")
                    message(FATAL_ERROR "ocudu_ue_l2_base link closure cannot inspect target '${target}' "
                                        "(${property}): unsupported generator expression '${link}'")
                endif ()
                if (NOT link MATCHES "^::@")
                    list(APPEND pending "${link}")
                endif ()
            endforeach ()
        endforeach ()
    endwhile ()

    list(REMOVE_ITEM visited ocudu_ue_l2_base)
    list(SORT visited)
    string(REPLACE ";" "\n" closure "${visited}")
    file(WRITE "${CMAKE_BINARY_DIR}/ue-l2-base-link-closure.txt" "${closure}\n")
endfunction()

cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL ue_check_l2_base_link_closure)
add_subdirectory(l1_l2)
add_subdirectory(pdcp)

add_subdirectory(rlc)
add_subdirectory(support)
