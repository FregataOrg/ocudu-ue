// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/cmdline/line_editor.h"
#include <gtest/gtest.h>

using namespace ocudu::app_services;

namespace {

class recording_console_writer : public console_line_writer
{
public:
  std::vector<std::string> output;

  // See interface for documentation.
  void write(std::string_view text) override { output.emplace_back(text); }

  // See interface for documentation.
  void set_live_block(std::string_view block) override {}

  // See interface for documentation.
  void refresh() override {}
};

class line_editor_test : public testing::TestWithParam<char>
{
protected:
  recording_console_writer out;
  line_editor              editor{out, "gnb> ", {}};
};

TEST_P(line_editor_test, empty_submission_does_not_print_an_extra_prompt)
{
  ASSERT_EQ(editor.feed(GetParam()), line_editor::outcome::line_ready);
  EXPECT_TRUE(editor.take_line().empty());
  EXPECT_TRUE(out.output.empty());
  EXPECT_EQ(editor.render(), "\rgnb> \x1b[K");
}

TEST_P(line_editor_test, whitespace_submission_does_not_print_an_extra_prompt)
{
  editor.feed(' ');
  editor.feed(' ');

  ASSERT_EQ(editor.feed(GetParam()), line_editor::outcome::line_ready);
  EXPECT_EQ(editor.take_line(), "  ");
  EXPECT_TRUE(out.output.empty());
  EXPECT_EQ(editor.render(), "\rgnb> \x1b[K");
}

TEST_P(line_editor_test, typed_command_is_echoed_once_before_the_fresh_prompt)
{
  editor.feed('t');

  ASSERT_EQ(editor.feed(GetParam()), line_editor::outcome::line_ready);
  EXPECT_EQ(editor.take_line(), "t");
  ASSERT_EQ(out.output.size(), 1U);
  EXPECT_EQ(out.output.front(), "gnb> t");
  EXPECT_EQ(editor.render(), "\rgnb> \x1b[K");
}

INSTANTIATE_TEST_SUITE_P(enter, line_editor_test, testing::Values('\r', '\n'));

} // namespace
