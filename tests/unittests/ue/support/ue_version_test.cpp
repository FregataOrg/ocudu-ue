// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "tests/ocudu_test_requirements.h"
#include "ocudu/support/versioning/build_info.h"
#include "ocudu/support/versioning/version.h"
#include "ocudu/ue/support/ue_version.h"
#include <gtest/gtest.h>
#include <string>

using namespace ocudu;

TEST(ue_version_test, app_name_is_ocudu_ue)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-05");
  EXPECT_STREQ(oue::get_ue_app_name(), "OCUDU UE");
}

TEST(ue_version_test, version_string_starts_with_app_name)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-05");
  std::string version = oue::get_ue_version_string();
  EXPECT_EQ(version.rfind(oue::get_ue_app_name(), 0), 0U) << version;
}

TEST(ue_version_test, version_string_contains_ocudu_version_and_build)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-05");
  std::string version = oue::get_ue_version_string();
  ASSERT_NE(std::string(get_version()), "");
  EXPECT_NE(version.find(get_version()), std::string::npos) << version;
  EXPECT_NE(version.find(get_build_hash()), std::string::npos) << version;
  EXPECT_NE(version.find(get_build_mode()), std::string::npos) << version;
}
