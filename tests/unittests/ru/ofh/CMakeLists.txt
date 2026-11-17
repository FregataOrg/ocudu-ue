# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

set_directory_properties(PROPERTIES LABELS "ofh")

add_executable(ru_ofh_cells_sharing_interface_validator_test ru_ofh_cells_sharing_interface_validator_test.cpp)
target_link_libraries(ru_ofh_cells_sharing_interface_validator_test ocudu_ru_ofh GTest::gtest GTest::gtest_main)
gtest_discover_tests(ru_ofh_cells_sharing_interface_validator_test)
