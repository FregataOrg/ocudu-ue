// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/cmdline/console_writer.h"
#include <optional>
#include <string>
#include <vector>

namespace ocudu {
namespace app_services {

/// \brief A line editor for the application console: history, cursor movement, tab completion.
///
/// Touches no terminal: bytes arrive through \ref feed, the prompt comes back out of \ref render,
/// and everything else goes to a \ref console_line_writer. An escape sequence split across two
/// reads is held until the rest arrives.
class line_editor
{
public:
  /// \param out where everything this draws goes.
  /// \param prompt printed at the start of each line.
  /// \param completions the command names Tab completes against.
  line_editor(console_line_writer& out, std::string prompt, std::vector<std::string> completions);

  line_editor(const line_editor&)            = delete;
  line_editor& operator=(const line_editor&) = delete;

  /// What \ref feed decided a byte meant.
  enum class outcome {
    /// Still editing; nothing for the caller to do.
    editing,
    /// A line was submitted and is available from \ref take_line.
    line_ready,
    /// End of input: Ctrl+D on an empty line, or the stream closed.
    eof
  };

  /// Feeds one byte of input.
  outcome feed(char byte);

  /// The completed line, valid after \ref feed returned \c line_ready.
  const std::string& take_line() const { return submitted; }

  /// \brief The prompt and the line being edited, as the terminal should draw them.
  ///
  /// Ends with the escape that places the cursor, so what is returned leaves it where the caret
  /// belongs.
  std::string render() const;

  /// Leaves the line just typed on screen and starts a fresh prompt below it.
  void close_prompt_line();

  /// Records \p line at the end of the history, unless it is blank or repeats the last entry.
  void remember(const std::string& line);

private:
  outcome handle_escape(char byte);
  void    handle_control(char byte);
  void    replace_buffer(std::string next);
  void    complete();

  std::string              prompt;
  std::vector<std::string> completions;

  std::string buffer;     ///< The line being edited.
  std::size_t cursor = 0; ///< Index into \c buffer.
  std::string submitted;

  std::vector<std::string> history;
  /// Position in the history; history.size() means the line being typed, held in \c stashed.
  std::size_t history_pos = 0;
  std::string stashed;

  /// Bytes of an escape sequence seen so far, empty when not in one.
  std::string escape;

  console_line_writer& out;
};

} // namespace app_services
} // namespace ocudu
