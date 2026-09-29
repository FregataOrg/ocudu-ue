// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/span.h"
#include <string_view>

namespace ocudu {
namespace app_services {

/// \brief What a command that keeps printing after \ref cmdline_command::execute returns needs.
///
/// Two questions: whether it is running, and how to stop it. Where its output goes is not one of
/// them, since it writes through a \ref console_writer like anything else that prints.
///
/// The console asks each command for one of these and leaves alone every command that has none.
class continuous_printer
{
public:
  virtual ~continuous_printer() = default;

  /// \brief Whether this is producing output of its own right now.
  ///
  /// An empty line stops what says yes here, instead of retyping the command over scrolling output.
  virtual bool is_printing() const = 0;

  /// Stops what \ref is_printing reported. A no-op when nothing is running.
  virtual void stop_printing() = 0;
};

/// \brief Command-line command interface.
///
/// This interface allows to define commands for the command line that change the behavior of the application.
class cmdline_command
{
public:
  /// Default destructor.
  virtual ~cmdline_command() = default;

  /// Returns the name of this command.
  virtual std::string_view get_name() const = 0;

  /// Returns the description of this command.
  virtual std::string_view get_description() const = 0;

  /// \brief What keeps printing once \ref execute has returned, or nullptr for a command whose
  /// output is over by then.
  ///
  /// The console draws its prompt after every command, so one that prints only from \ref execute
  /// has nothing to arrange.
  virtual continuous_printer* get_continuous_printer() { return nullptr; }

  /// Execute this command with the given arguments.
  virtual void execute(span<const std::string> args) = 0;
};

} // namespace app_services
} // namespace ocudu
