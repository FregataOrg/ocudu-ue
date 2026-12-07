# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI

# Test labels of the UE, documented in docs/ue/testing.md. Every UE test has the label "ue", exactly one area label
# and, optionally, extra labels.
set(UE_TEST_AREA_LABELS
    ue_support ue_pdcp ue_rlc ue_sdap ue_mac ue_rrc ue_nas ue_sec ue_vl1 ue_app ue_loopback ue_e2e_vl1
    ue_phy_split72 ue_phy_split8
    CACHE INTERNAL "Area labels of UE tests")
set(UE_TEST_EXTRA_LABELS tsan ue_rtsan CACHE INTERNAL "Optional labels of UE tests")

# ue_add_gtest(<name> SOURCES <file>... LABELS <label>... [LIBS <target>...])
#
# Adds a gtest executable that links GTest::gtest and ocudu_gtest_main, registers its tests with the label "ue" plus
# LABELS, and adds it to ue_all. LABELS takes exactly one area label and any extra labels.
function(ue_add_gtest name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "" "SOURCES;LIBS;LABELS")
    if (arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "ue_add_gtest(${name}): unknown arguments: ${arg_UNPARSED_ARGUMENTS}")
    endif ()
    if (NOT arg_SOURCES)
        message(FATAL_ERROR "ue_add_gtest(${name}): SOURCES is required")
    endif ()

    set(area_labels "")
    foreach (label IN LISTS arg_LABELS)
        if (label IN_LIST UE_TEST_AREA_LABELS)
            list(APPEND area_labels ${label})
        elseif (NOT label IN_LIST UE_TEST_EXTRA_LABELS)
            message(FATAL_ERROR "ue_add_gtest(${name}): unknown label '${label}', see docs/ue/testing.md")
        endif ()
    endforeach ()
    list(LENGTH area_labels area_count)
    if (NOT area_count EQUAL 1)
        message(FATAL_ERROR
                "ue_add_gtest(${name}): LABELS needs exactly one of ${UE_TEST_AREA_LABELS}, got '${area_labels}'")
    endif ()

    add_executable(${name} ${arg_SOURCES})
    target_link_libraries(${name} ${arg_LIBS} GTest::gtest ocudu_gtest_main)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR})

    # The top-level wrapper of gtest_discover_tests forwards its arguments through ${ARGV}, which drops the escaping
    # that a label list needs inside PROPERTIES. The labels are therefore set by a second include file that ctest reads
    # after the one of gtest_discover_tests, using the list of discovered tests.
    gtest_discover_tests(${name} TEST_LIST ${name}_TESTS)
    set(labels ue ${arg_LABELS})
    set(label_file "${CMAKE_CURRENT_BINARY_DIR}/${name}_ue_labels.cmake")
    file(WRITE "${label_file}"
         "if (${name}_TESTS)\n"
         "  set_tests_properties(\${${name}_TESTS} PROPERTIES LABELS \"${labels}\")\n"
         "endif ()\n")
    set_property(DIRECTORY APPEND PROPERTY TEST_INCLUDE_FILES "${label_file}")
    add_dependencies(ue_all ${name})
endfunction()
add_subdirectory(l1_l2)
add_subdirectory(loopback)
add_subdirectory(pdcp)

add_subdirectory(rlc)
add_subdirectory(stack)
add_subdirectory(support)
