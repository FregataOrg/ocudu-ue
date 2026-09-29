// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include <string_view>

namespace ocudu {
namespace app_services {

/// \brief Where a command writes after \ref cmdline_command::execute has returned.
///
/// The console draws its prompt after every command, so one that prints only from there needs
/// nothing. This is the whole of what a command may do to the terminal: the prompt and the mode it
/// is read in belong to the console.
class console_writer
{
public:
  virtual ~console_writer() = default;

  /// \brief Writes \p text above the live region, adding a trailing newline if it has none.
  ///
  /// Safe from any thread.
  virtual void write(std::string_view text) = 0;

  /// \brief Replaces the block held at the bottom, painted over rather than scrolled away.
  ///
  /// Empty clears it. No prompt is drawn under it, which every replacement would redraw.
  virtual void set_live_block(std::string_view block) = 0;
};

/// \brief What draws the prompt, the last line of the live region.
///
/// Wider than \ref console_writer because the prompt is part of the live region rather than
/// something written above it: changing it redraws the region in place.
class console_line_writer : public console_writer
{
public:
  /// Draws the live region again, for a prompt whose content changed.
  virtual void refresh() = 0;
};

} // namespace app_services
} // namespace ocudu
