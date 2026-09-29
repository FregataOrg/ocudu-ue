// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/services/cmdline/line_editor.h"
#include <cctype>
#include <fmt/format.h>

using namespace ocudu;
using namespace app_services;

namespace {

constexpr char CTRL_A = 0x01;
constexpr char CTRL_C = 0x03;
constexpr char CTRL_D = 0x04;
constexpr char CTRL_E = 0x05;
constexpr char CTRL_K = 0x0b;
constexpr char CTRL_U = 0x15;
constexpr char CTRL_W = 0x17;
constexpr char ESC    = 0x1b;
constexpr char DEL    = 0x7f;

/// The longest string every candidate starts with. "" when they disagree at the first character.
std::string common_prefix(const std::vector<std::string>& candidates)
{
  if (candidates.empty()) {
    return {};
  }
  std::string prefix = candidates.front();
  for (const std::string& c : candidates) {
    while (c.compare(0, prefix.size(), prefix) != 0) {
      prefix.pop_back();
    }
  }
  return prefix;
}

} // namespace

line_editor::line_editor(console_line_writer& out_, std::string prompt_, std::vector<std::string> completions_) :
  prompt(std::move(prompt_)), completions(std::move(completions_)), out(out_)
{
}

void line_editor::close_prompt_line()
{
  // Written rather than left where it is: it joins what has scrolled by, and the terminal draws the
  // prompt again underneath, empty.
  out.write(prompt + buffer);
}

std::string line_editor::render() const
{
  // Carriage return, the line, erase what the previous line left beyond it, then place the cursor.
  std::string       line     = fmt::format("\r{}{}\x1b[K", prompt, buffer);
  const std::size_t from_end = buffer.size() - cursor;
  if (from_end > 0) {
    line += fmt::format("\x1b[{}D", from_end);
  }
  return line;
}

void line_editor::replace_buffer(std::string next)
{
  buffer = std::move(next);
  cursor = buffer.size();
  out.refresh();
}

void line_editor::remember(const std::string& line)
{
  if (not line.empty() and (history.empty() or history.back() != line)) {
    history.push_back(line);
  }
  history_pos = history.size();
  stashed.clear();
}

void line_editor::complete()
{
  std::vector<std::string> matches;
  for (const std::string& c : completions) {
    if (c.compare(0, buffer.size(), buffer) == 0) {
      matches.push_back(c);
    }
  }
  if (matches.empty()) {
    return;
  }
  if (matches.size() == 1) {
    replace_buffer(matches.front() + " ");
    return;
  }
  // Several candidates: extend as far as they agree, then list them, as a shell does. Listing
  // costs the current line, so the prompt is drawn again underneath.
  const std::string prefix = common_prefix(matches);
  if (prefix.size() > buffer.size()) {
    replace_buffer(prefix);
    return;
  }
  std::string listing;
  for (const std::string& m : matches) {
    listing += fmt::format("  {}\n", m);
  }
  out.write(listing);
}

line_editor::outcome line_editor::handle_escape(char byte)
{
  escape.push_back(byte);

  // "\x1b[" or "\x1bO" so far: waiting for the character that says what this is.
  if (escape.size() == 2) {
    if (escape[1] != '[' and escape[1] != 'O') {
      // A bare Esc, or something this does not model. The key that followed is what the operator
      // typed, so it is kept rather than swallowed with the sequence that turned out not to be one.
      escape.clear();
      if (static_cast<unsigned char>(byte) >= 0x20 and byte != DEL) {
        buffer.insert(cursor++, 1, byte);
        out.refresh();
      }
    }
    return outcome::editing;
  }

  // From the third byte on, a digit or ';' is a parameter of a "\x1b[<params><final>" form, such as
  // Delete's \x1b[3~ or Ctrl+Right's \x1b[1;5C, whose final byte has not arrived. Anything else is
  // that final byte; terminating early types the rest of the sequence.
  if (std::isdigit(static_cast<unsigned char>(byte)) != 0 or byte == ';') {
    if (escape.size() > 8) {
      // Runaway: give up rather than grow without bound.
      escape.clear();
    }
    return outcome::editing;
  }

  const std::string seq = escape;
  escape.clear();

  // Up.
  if (seq == "\x1b[A" or seq == "\x1bOA") {
    if (history_pos > 0) {
      if (history_pos == history.size()) {
        // Keep what was being typed, to come back to.
        stashed = buffer;
      }
      replace_buffer(history[--history_pos]);
    }
  }
  // Down.
  else if (seq == "\x1b[B" or seq == "\x1bOB") {
    if (history_pos < history.size()) {
      ++history_pos;
      replace_buffer(history_pos == history.size() ? stashed : history[history_pos]);
    }
  }
  // Right.
  else if (seq == "\x1b[C" or seq == "\x1bOC") {
    if (cursor < buffer.size()) {
      ++cursor;
      out.refresh();
    }
  }
  // Left.
  else if (seq == "\x1b[D" or seq == "\x1bOD") {
    if (cursor > 0) {
      --cursor;
      out.refresh();
    }
  } else if (seq == "\x1b[H" or seq == "\x1bOH" or seq == "\x1b[1~") {
    cursor = 0;
    out.refresh();
  } else if (seq == "\x1b[F" or seq == "\x1bOF" or seq == "\x1b[4~") {
    cursor = buffer.size();
    out.refresh();
  }
  // Delete.
  else if (seq == "\x1b[3~") {
    if (cursor < buffer.size()) {
      buffer.erase(cursor, 1);
      out.refresh();
    }
  }
  return outcome::editing;
}

void line_editor::handle_control(char byte)
{
  switch (byte) {
    case CTRL_A:
      cursor = 0;
      break;
    case CTRL_E:
      cursor = buffer.size();
      break;
    case CTRL_U:
      buffer.erase(0, cursor);
      cursor = 0;
      break;
    case CTRL_K:
      buffer.erase(cursor);
      break;
    case CTRL_W: {
      const std::size_t end = buffer.find_last_not_of(' ', cursor == 0 ? 0 : cursor - 1);
      if (end == std::string::npos) {
        buffer.erase(0, cursor);
        cursor = 0;
        break;
      }
      const std::size_t start = buffer.find_last_of(' ', end);
      const std::size_t from  = start == std::string::npos ? 0 : start + 1;
      buffer.erase(from, cursor - from);
      cursor = from;
      break;
    }
    case CTRL_C:
      // Only reached when the terminal generates no signals; otherwise Ctrl+C never gets here.
      // Either way the line goes.
      buffer.clear();
      cursor = 0;
      break;
    default:
      return;
  }
  out.refresh();
}

line_editor::outcome line_editor::feed(char byte)
{
  if (not escape.empty()) {
    return handle_escape(byte);
  }

  switch (byte) {
    case ESC:
      escape.push_back(byte);
      return outcome::editing;

    case '\r':
    case '\n':
      // Blank submissions stop output or request help without adding a prompt to scrollback.
      if (buffer.find_first_not_of(' ') != std::string::npos) {
        close_prompt_line();
      }
      submitted = buffer;
      buffer.clear();
      cursor = 0;
      return outcome::line_ready;

    case CTRL_D:
      if (buffer.empty()) {
        close_prompt_line();
        return outcome::eof;
      }
      // Otherwise Ctrl+D is forward-delete, as everywhere else.
      if (cursor < buffer.size()) {
        buffer.erase(cursor, 1);
        out.refresh();
      }
      return outcome::editing;

    case DEL:
    case '\b':
      if (cursor > 0) {
        buffer.erase(--cursor, 1);
        out.refresh();
      }
      return outcome::editing;

    case '\t':
      complete();
      return outcome::editing;

    default:
      break;
  }

  if (static_cast<unsigned char>(byte) < 0x20) {
    handle_control(byte);
    return outcome::editing;
  }

  buffer.insert(cursor++, 1, byte);
  out.refresh();
  return outcome::editing;
}
