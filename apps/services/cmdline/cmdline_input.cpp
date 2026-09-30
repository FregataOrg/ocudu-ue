// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cmdline_input.h"
#include "cmdline_parsing.h"
#include "ocudu/ocudulog/ocudulog.h"

using namespace ocudu;
using namespace app_services;

cmdline_input::cmdline_input(console_terminal&                      terminal_,
                             span<std::unique_ptr<cmdline_command>> commands,
                             std::string                            prompt) :
  logger(ocudulog::fetch_basic_logger("APP")), terminal(terminal_), dispatch(terminal_, commands, terminal_.edited())
{
  // The terminal answered whether there is one at both ends, and took it if so.
  if (terminal.edited()) {
    editor = std::make_unique<line_editor>(terminal, std::move(prompt), dispatch.names());
    // The prompt is the last line of what the terminal keeps at the bottom, so it is rendered again
    // after anything writes above it.
    terminal.set_prompt([this]() { return editor->render(); });
  }

  // The terminal owns the descriptor: it set the mode the input is read in.
  if (not terminal.on_input(*this)) {
    terminal.clear_prompt();
    editor.reset();
  }
}

cmdline_input::~cmdline_input()
{
  // Both withdrawn together: the terminal outlives this in every application, and holds a pointer
  // to it for as long as it reads.
  terminal.clear_prompt();
  stop_reading();
}

void cmdline_input::draw_prompt() const
{
  // Through the terminal, which redraws the block a command may be keeping above the prompt.
  terminal.refresh();
}

void cmdline_input::run_line(const std::string& line)
{
  // The ';' separator works on an edited line too, as it does when piped.
  const std::vector<std::string> cmd_list = string_parse_list(line, ';');
  if (cmd_list.empty()) {
    // A blank line is a command in itself: it stops whatever is printing, or prints the help.
    dispatch.run(line);
    return;
  }
  for (const std::string& cmd : cmd_list) {
    dispatch.run(cmd);
  }
}

void cmdline_input::parse_edited(span<const char> bytes)
{
  for (auto byte : bytes) {
    const line_editor::outcome what = editor->feed(byte);
    if (what == line_editor::outcome::eof) {
      // Ctrl+D on an empty line: stop reading rather than spin on a descriptor that polls readable
      // forever, but leave the application running.
      terminal.write("Console closed.");
      stop_reading();
      return;
    }
    if (what != line_editor::outcome::line_ready) {
      continue;
    }
    const std::string line = editor->take_line();
    editor->remember(line);

    run_line(line);

    if (dispatch.quit_requested()) {
      // Given up here rather than at teardown, so shutdown messages print to a normal terminal.
      stop_reading();
      return;
    }
    draw_prompt();
  }
}

void cmdline_input::on_new_input(span<const char> bytes, bool closed)
{
  logger.debug("read {} B from the console", bytes.size());

  if (editor != nullptr) {
    parse_edited(bytes);
  } else {
    // Unedited, so the lines arrive whole. A pipe delivers as many as it has buffered, which is why
    // they are split out rather than taken as one.
    const std::vector<std::string> lines = string_parse_list(std::string(bytes.begin(), bytes.end()), '\n');
    for (const std::string& line : lines) {
      run_line(line);
      if (dispatch.quit_requested()) {
        stop_reading();
        return;
      }
    }
  }

  if (closed) {
    stop_reading();
  }
}

void cmdline_input::stop_reading()
{
  terminal.stop_reading();
  editor.reset();
}
