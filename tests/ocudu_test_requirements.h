// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

/// \file
/// \brief Tagging of unit tests with the requirements they cover.

/// \brief Tags the gtest case that follows with the requirement identifiers it covers.
///
/// The identifiers must exist in the feature list of the requirement coverage report. Place the tag
/// directly above the TEST or TEST_F it applies to:
/// \code
/// OCUDU_TEST_REQUIREMENTS("MVP-FUNC-SVCS-16-8-d")
/// TEST_F(my_fixture, my_case)
/// \endcode
///
/// The macro expands to nothing. ocudu_gtest_discover_tests() reads the tags out of the test sources
/// and turns them into ctest labels, which reach the report through the ctest JUnit output.
#define OCUDU_TEST_REQUIREMENTS(...)
