// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "cmdline_command.h"
#include "console_writer.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/logger.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ocudu {
namespace app_services {

/// \brief Runs the commands a line names.
///
/// Knows nothing of terminals, descriptors or the line a command was typed on: it is handed a line
/// and runs what it names, writing through \ref console_writer. It also decides which command may
/// keep printing, holding it to one at a time.
class cmdline_command_dispatcher
{
public:
  /// \param out where the commands and this write.
  /// \param commands_ the commands to register, alongside the built-in ones.
  /// \param edited_ whether the line is edited, which the command list mentions.
  cmdline_command_dispatcher(console_writer& out, span<std::unique_ptr<cmdline_command>> commands_, bool edited_);

  /// Runs what \p command names, or prints the list when it names nothing.
  void run(const std::string& command);

  /// Whether the built-in quit command has run.
  bool quit_requested() const { return quitting; }

  /// The registered command names, sorted, for a line editor to complete against.
  std::vector<std::string> names() const;

private:
  /// Prints the registered commands.
  void print_help();

  ocudulog::basic_logger&                                           logger;
  console_writer&                                                   out;
  std::unordered_map<std::string, std::unique_ptr<cmdline_command>> commands;
  /// Set by the quit command before it raises the signal.
  bool quitting = false;
  /// Whether the line is edited.
  bool edited;
};

} // namespace app_services
} // namespace ocudu
