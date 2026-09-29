// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/services/cmdline/console_terminal.h"
#include <array>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <fmt/format.h>
#include <termios.h>
#include <unistd.h>

using namespace ocudu;
using namespace app_services;

/// \brief The settings to give back, and whether they were taken.
///
/// At file scope because the restore also runs from an exit handler.
static struct termios    settings_before_raw;
static std::atomic<bool> terminal_is_raw{false};

/// Restores the terminal's echo and line discipline.
static void restore_terminal()
{
  if (terminal_is_raw.exchange(false)) {
    ::tcsetattr(STDIN_FILENO, TCSANOW, &settings_before_raw);
  }
}

namespace {

/// Lines \p text occupies once written, counting a last line that does not end in a newline.
unsigned count_lines(std::string_view text)
{
  if (text.empty()) {
    return 0;
  }
  unsigned lines = 0;
  for (char c : text) {
    lines += (c == '\n') ? 1 : 0;
  }
  return lines + ((text.back() == '\n') ? 0 : 1);
}

} // namespace

console_terminal::console_terminal(io_broker&              io_broker_,
                                   task_executor&          console_exec_,
                                   ocudulog::basic_logger& logger_,
                                   std::string_view        log_filename) :
  broker(io_broker_),
  console_exec(console_exec_),
  logger(logger_),
  // The log writing here too leaves the terminal untaken: its lines move the cursor unseen, and
  // painting over a region means knowing where the cursor is.
  terminal(::isatty(STDOUT_FILENO) == 1 and log_filename != "stdout")
{
  // A line is edited only with a terminal at both ends: keystrokes arrive on one, the line is drawn
  // on the other.
  if (not terminal or ::isatty(STDIN_FILENO) != 1) {
    return;
  }
  // Changing the settings from a background process group raises SIGTTOU, which stops the
  // application. Nobody is typing at it either, so leave it unedited.
  if (::tcgetpgrp(STDIN_FILENO) != ::getpgrp()) {
    return;
  }
  if (::tcgetattr(STDIN_FILENO, &settings_before_raw) != 0) {
    return;
  }
  struct termios raw = settings_before_raw;
  // Not cfmakeraw: it clears ISIG, and Ctrl+C must keep reaching the application. Dropping canonical
  // mode and echo buys per-keystroke input and a line this draws itself.
  raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
  raw.c_cc[VMIN]  = 1;
  raw.c_cc[VTIME] = 0;
  if (::tcsetattr(STDIN_FILENO, TCSANOW, &raw) != 0) {
    return;
  }
  raw_mode = true;

  // An exit that never runs the destructor would leave the operator without echo, typing `reset`
  // blind. Both handlers are needed: report_error() ends in quick_exit, which runs only the second.
  if (not terminal_is_raw.exchange(true)) {
    std::atexit([]() { restore_terminal(); });
    std::at_quick_exit([]() { restore_terminal(); });
  }
}

console_terminal::~console_terminal()
{
  restore_terminal();
}

void console_terminal::erase_live()
{
  if (not terminal) {
    return;
  }
  // Back to the first column, then everything below it goes: one escape rather than one per line,
  // and it clears a block that has grown shorter.
  std::string out = "\r";
  if (live_lines != 0) {
    out += fmt::format("\x1b[{}A", live_lines);
  }
  out += "\x1b[J";
  fmt::print("{}", out);
}

void console_terminal::draw_live(bool with_prompt)
{
  if (not terminal) {
    return;
  }
  if (not live_block.empty()) {
    fmt::print("{}", live_block);
    if (live_block.back() != '\n') {
      fmt::print("\n");
    }
  }
  // The prompt sits on the line the block ends at, so stepping back over the block reaches the same
  // place whether or not it was drawn.
  live_lines = count_lines(live_block);
  if (with_prompt and prompt) {
    // Rendered rather than drawn by its owner: the cursor is placed here, so the text that follows
    // it belongs here too.
    fmt::print("{}", prompt());
  }
  std::fflush(stdout);
}

void console_terminal::write(std::string_view text)
{
  // Carried to the console's context, which owns the terminal: this is reached from the metrics
  // context and the logger's thread too. The text is copied because it does not outlive the call.
  if (not console_exec.defer([this, owned = std::string(text)]() { write_now(owned); })) {
    // Nothing to fall back on: writing it here is what the hop exists to avoid.
    return;
  }
}

void console_terminal::write_now(const std::string& text)
{
  if (not terminal) {
    // Nothing is painted, so the text is the whole story.
    fmt::print("{}", text);
    if (not text.empty() and text.back() != '\n') {
      fmt::print("\n");
    }
    std::fflush(stdout);
    return;
  }

  erase_live();
  fmt::print("{}", text);
  if (not text.empty() and text.back() != '\n') {
    fmt::print("\n");
  }
  draw_live(true);
}

void console_terminal::set_live_block(std::string_view block)
{
  if (not terminal) {
    // A block nobody can paint over is written where it falls, or it would never be seen at all.
    if (not block.empty()) {
      fmt::print("{}", block);
      if (block.back() != '\n') {
        fmt::print("\n");
      }
      std::fflush(stdout);
    }
    return;
  }

  erase_live();
  live_block.assign(block);
  draw_live(false);
}

void console_terminal::set_prompt(std::function<std::string()> render)
{
  prompt = std::move(render);
}

void console_terminal::clear_prompt()
{
  prompt = nullptr;
}

void console_terminal::draw_first_prompt()
{
  if (not console_exec.defer([this]() { refresh(); })) {
    return;
  }
}

bool console_terminal::on_input(console_input_notifier& notifier)
{
  input = &notifier;

  // Non-blocking, so a read returns what has arrived rather than waiting for a line.
  int flags = ::fcntl(STDIN_FILENO, F_GETFL, 0);
  if (flags == -1 or ::fcntl(STDIN_FILENO, F_SETFL, flags | O_NONBLOCK) == -1) {
    logger.error("Console input unavailable: standard input cannot be read without blocking.");
    input = nullptr;
    return false;
  }

  stdin_handle = broker.register_fd(
      unique_fd(STDIN_FILENO, false),
      console_exec,
      [this]() { read_input(); },
      [this](io_broker::error_code code) { handle_io_error(code); });

  if (not stdin_handle.registered()) {
    // The broker logs the cause, a regular input file among them: those cannot be watched at all.
    // Said again here for the effect, since a console that reads nothing still looks alive.
    logger.error("Console input unavailable: standard input cannot be watched.");
    input = nullptr;
    return false;
  }

  return true;
}

void console_terminal::stop_reading()
{
  stdin_handle.reset();
  input = nullptr;
}

void console_terminal::handle_io_error(io_broker::error_code code)
{
  // Reached on the broker's own thread, not the console's context, so nothing here touches what the
  // console reads. Nor does it need to: the broker drops the descriptor before reporting, so no
  // further read arrives. The application keeps running, since the console is how an operator
  // reaches it rather than what it runs on.
  //
  // A container with no interactive session hangs up stdin at once, so a hang up is ordinary.
  if (code == io_broker::error_code::hang_up) {
    logger.info("Console input closed: no interactive terminal.");
    return;
  }
  logger.warning("Console input closed: the terminal reported an error.");
}

void console_terminal::read_input()
{
  static constexpr size_t             read_chunk       = 256;
  unsigned                            total_bytes_read = 0;
  bool                                closed           = false;
  std::array<uint8_t, 4 * read_chunk> buffer;

  do {
    // Read until EWOULDBLOCK is set.
    int bytes_read = ::read(STDIN_FILENO, &buffer[total_bytes_read], read_chunk);
    if (bytes_read < 0) {
      if (errno == EWOULDBLOCK or errno == EAGAIN or errno == EINTR) {
        break;
      }
    } else if (bytes_read == 0) {
      // End of input. Broken out of rather than returned from: a pipe delivers the last commands
      // together with the end, and returning would discard them.
      closed = true;
      break;
    }

    total_bytes_read += bytes_read;
    if (total_bytes_read + read_chunk > buffer.size()) {
      break;
    }
  } while (true);

  if (input != nullptr) {
    input->on_new_input({reinterpret_cast<const char*>(buffer.data()), total_bytes_read}, closed);
  }
}

void console_terminal::refresh()
{
  if (not terminal) {
    return;
  }
  erase_live();
  draw_live(true);
}
