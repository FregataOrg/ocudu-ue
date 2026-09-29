// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "apps/services/cmdline/console_writer.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/support/executors/task_executor.h"
#include "ocudu/support/io/io_broker.h"
#include <functional>
#include <string>
#include <string_view>

namespace ocudu {
namespace app_services {

/// What the bytes read from the console's terminal are given to.
class console_input_notifier
{
public:
  virtual ~console_input_notifier() = default;

  /// \brief Called on the console's context with what was read.
  ///
  /// \param closed the input has ended, so no further call follows.
  virtual void on_new_input(span<const char> bytes, bool closed) = 0;
};

/// \brief The console's terminal.
///
/// Divided in two: written text scrolls away above, and a live region at the bottom holds the block
/// a command keeps up to date, with the prompt beneath it. Writing steps around the region, so a log
/// line lands above the block being watched and the line being typed survives both.
///
/// Every method runs on the console's context. \ref write hops onto it; the rest is called from
/// there. The terminal is left untaken when something outside the console writes here too, since
/// painting over a region means knowing where the cursor is.
class console_terminal : public console_line_writer
{
public:
  /// Takes the terminal, if there is one to take.
  ///
  /// \param io_broker where the input descriptor is watched.
  /// \param console_exec the context that owns the terminal.
  /// \param logger the logger for console input diagnostics.
  /// \param log_filename where the log writes. Sharing this terminal leaves it untaken.
  console_terminal(io_broker&              io_broker,
                   task_executor&          console_exec,
                   ocudulog::basic_logger& logger,
                   std::string_view        log_filename);

  /// Gives the terminal back.
  ~console_terminal();

  /// Whether a line can be edited here: a terminal at both ends, out of canonical mode.
  bool edited() const { return raw_mode; }

  // See interface for documentation.
  void write(std::string_view text) override;

  // See interface for documentation.
  void set_live_block(std::string_view block) override;

  /// \brief Registers what renders the prompt, the last line of the live region.
  ///
  /// \p render returns the text to draw, cursor escapes included, and is called as part of whatever
  /// write uncovered the prompt.
  ///
  /// \warning Call on the console's context, as with \ref refresh.
  void set_prompt(std::function<std::string()> render);

  /// Unregisters the prompt renderer.
  void clear_prompt();

  // See interface for documentation.
  void refresh() override;

  /// \brief Draws the prompt for the first time, from the application's own thread.
  ///
  /// Separate from registering it, so it lands after the startup banner rather than above it.
  void draw_first_prompt();

  /// \brief Registers where the bytes read here go, and starts reading.
  ///
  /// \p notifier must outlive the reading. Reading stops at \ref stop_reading, and on a
  /// descriptor error the broker reports.
  ///
  /// \return True if input monitoring starts successfully, false otherwise.
  bool on_input(console_input_notifier& notifier);

  /// \brief Stops watching the input descriptor, leaving the application running.
  ///
  /// Allowed from inside the read callback, which an ended input would otherwise keep triggering.
  void stop_reading();

private:
  /// Erases the live region and leaves the cursor at its first column.
  void erase_live();

  /// Writes the live region, with the prompt beneath it or not, and leaves the cursor at its end.
  void draw_live(bool with_prompt);

  /// Writes \p text above the live region.
  void write_now(const std::string& text);

  /// Reads the input descriptor and hands what it holds to \c input.
  void read_input();

  /// Gives up reading after the broker reports the input descriptor unusable.
  void handle_io_error(io_broker::error_code code);

  io_broker&              broker;
  task_executor&          console_exec;
  ocudulog::basic_logger& logger;
  bool                    terminal;
  /// Whether the terminal was taken out of canonical mode.
  bool                         raw_mode = false;
  std::string                  live_block;
  std::function<std::string()> prompt;
  /// Lines the live block occupies.
  unsigned live_lines = 0;

  /// Where the bytes read here go. Null while nothing is reading.
  console_input_notifier* input = nullptr;

  /// Last, so it is destroyed first: no read callback runs while the settings are restored.
  io_broker::subscriber stdin_handle;
};

} // namespace app_services
} // namespace ocudu
