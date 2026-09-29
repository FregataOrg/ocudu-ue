// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "cmdline_command_dispatcher.h"
#include "console_terminal.h"
#include "line_editor.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/logger.h"
#include <memory>
#include <string>

namespace ocudu {
namespace app_services {

/// \brief Turns keystrokes into lines, and hands them on to be run.
///
/// An edited terminal drives the line through a \ref line_editor: history on the arrow keys, tab
/// completion over the command names and the usual editing. Otherwise input is read unedited, so
/// scripted use is unaffected. Either way \c ';' carries several commands on one line.
///
/// Runs entirely on the console's context, which the terminal hands it what it reads from.
class cmdline_input : public console_input_notifier
{
public:
  /// \param terminal where this reads from and draws its prompt through.
  /// \param prompt printed before each line when the terminal is edited.
  cmdline_input(console_terminal& terminal, span<std::unique_ptr<cmdline_command>> commands, std::string prompt = "> ");

  /// Takes the prompt back from the terminal, and stops it reading into this.
  ~cmdline_input();

  /// \brief See \ref console_input_notifier::on_new_input.
  ///
  /// Runs what the terminal read: an edited line, or commands as they were piped in.
  void on_new_input(span<const char> bytes, bool closed) override;

private:
  /// Feeds \p bytes through the line editor, running each line it completes.
  void parse_edited(span<const char> bytes);

  /// Runs each command \p line names, and redraws the prompt beneath what they printed.
  void run_line(const std::string& line);

  /// Draws the prompt, if this console has one.
  void draw_prompt() const;

  /// Gives up the line editor and asks the terminal to stop reading, leaving the application running.
  void stop_reading();

  ocudulog::basic_logger& logger;
  /// Everything this writes goes here, so it takes turns with whatever else does.
  console_terminal& terminal;
  /// What runs the lines this assembles.
  cmdline_command_dispatcher dispatch;
  /// Null without a terminal at both ends.
  std::unique_ptr<line_editor> editor;
};

} // namespace app_services
} // namespace ocudu
