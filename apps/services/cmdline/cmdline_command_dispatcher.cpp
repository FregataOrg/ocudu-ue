// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "cmdline_command_dispatcher.h"
#include "cmdline_parsing.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/string_parsing_utils.h"
#include <algorithm>
#include <chrono>
#include <csignal>
#include <fmt/format.h>
#include <numeric>
#include <thread>

using namespace ocudu;
using namespace app_services;

namespace {

/// Command that manages closing the application.
class close_app_command : public cmdline_command
{
public:
  /// \param quitting_ set before the signal is raised, so no further prompt is drawn.
  explicit close_app_command(bool& quitting_) : quitting(quitting_) {}

  // See interface for documentation.
  std::string_view get_name() const override { return "q"; }

  // See interface for documentation.
  std::string_view get_description() const override { return ":                                    quit application"; }

  // See interface for documentation.
  void execute(span<const std::string> args) override
  {
    quitting = true;
    std::raise(SIGTERM);
  }

private:
  bool& quitting;
};

/// Command that sleeps the application.
class sleep_app_command : public cmdline_command
{
public:
  explicit sleep_app_command(console_writer& out_) : out(out_) {}

  // See interface for documentation.
  std::string_view get_name() const override { return "sleep"; }

  // See interface for documentation.
  std::string_view get_description() const override
  {
    return " <seconds>:                      stops the execution of console sequential commands for the specified time";
  }

  // See interface for documentation.
  void execute(span<const std::string> args) override
  {
    // Verify that the number of arguments is valid.
    if (args.size() != 1) {
      out.write("Invalid sleep command syntax. Usage: sleep <seconds>");
      return;
    }

    // Parse seconds.
    expected<int64_t, std::string> seconds = parse_int<int64_t>(args.front());

    // Verify the argument is numeric.
    if (not seconds.has_value()) {
      out.write(fmt::format("{}.", seconds.error()));
      return;
    }

    // Verify it is not negative.
    if (seconds.value() < 0) {
      out.write("The number of seconds to sleep cannot be negative.");
      return;
    }

    std::this_thread::sleep_for(std::chrono::seconds(seconds.value()));
  }

private:
  console_writer& out;
};

} // namespace

cmdline_command_dispatcher::cmdline_command_dispatcher(console_writer&                        out_,
                                                       span<std::unique_ptr<cmdline_command>> commands_,
                                                       bool                                   edited_) :
  logger(ocudulog::fetch_basic_logger("APP")), out(out_), edited(edited_)
{
  // Add the sleep command.
  {
    auto  sleep_cmd = std::make_unique<sleep_app_command>(out);
    auto& cmd       = commands[std::string(sleep_cmd->get_name())];
    cmd             = std::move(sleep_cmd);
  }
  // Add the close command.
  {
    auto  close_cmd = std::make_unique<close_app_command>(quitting);
    auto& cmd       = commands[std::string(close_cmd->get_name())];
    cmd             = std::move(close_cmd);
  }

  // Store the commands.
  for (auto& app_cmd : commands_) {
    auto& cmd = commands[std::string(app_cmd->get_name())];
    cmd       = std::move(app_cmd);
  }
}

std::vector<std::string> cmdline_command_dispatcher::names() const
{
  std::vector<std::string> out_names(commands.size());
  std::transform(
      commands.begin(), commands.end(), out_names.begin(), [](const auto& command) { return command.first; });
  return out_names;
}

void cmdline_command_dispatcher::run(const std::string& command)
{
  // Break the command into a list of arguments.
  std::vector<std::string> arg_list;
  string_parse_list(command, ' ', arg_list);

  // A line of nothing but spaces parses to no arguments at all, and reads as an empty one.
  if (arg_list.empty()) {
    // Enter means "stop" while something is printing and "what can I type" when nothing is;
    // otherwise the help scrolls past under the output being stopped.
    bool was_printing = false;
    for (auto& running : commands) {
      continuous_printer* printing = running.second->get_continuous_printer();
      if (printing != nullptr and printing->is_printing()) {
        printing->stop_printing();
        was_printing = true;
      }
    }
    if (not was_printing) {
      print_help();
    }
    return;
  }

  if (auto cmd = commands.find(arg_list.front()); cmd != commands.end()) {
    cmd->second->execute(span<const std::string>(arg_list).last(arg_list.size() - 1));
    // One at a time, by choice rather than by need: a write lands above the live region, so two
    // printers coexist, but a table arriving every second over a block being watched is unreadable.
    // The one just started keeps the terminal.
    continuous_printer* started = cmd->second->get_continuous_printer();
    if (started != nullptr and started->is_printing()) {
      for (auto& other : commands) {
        continuous_printer* printing = other.second->get_continuous_printer();
        if (other.first != cmd->first and printing != nullptr and printing->is_printing()) {
          printing->stop_printing();
        }
      }
    }
  } else {
    print_help();
  }
}

/// \brief Splits a description into the argument syntax and the text.
///
/// Descriptions are written as "<args>: text", so the argument syntax can sit with the name and the
/// text be aligned by measurement rather than by spaces in a string literal.
static std::pair<std::string, std::string> split_description(std::string_view description)
{
  const std::size_t colon = description.find(':');
  if (colon == std::string_view::npos) {
    return {{}, std::string(description)};
  }
  std::string       args{description.substr(0, colon)};
  std::string       text{description.substr(colon + 1)};
  const std::size_t first = text.find_first_not_of(' ');
  text.erase(0, first == std::string::npos ? text.size() : first);
  return {args, text};
}

void cmdline_command_dispatcher::print_help()
{
  std::vector<std::pair<std::string, std::string>> rows;
  rows.reserve(commands.size());
  for (const auto& command : commands) {
    auto [args, text] = split_description(command.second->get_description());
    rows.emplace_back(std::string(command.second->get_name()) + args, text);
  }

  const std::size_t width =
      std::accumulate(rows.begin(), rows.end(), std::size_t{0}, [](std::size_t max_width, const auto& row) {
        return std::max(max_width, row.first.size());
      });

  // Continuation lines carry their own hand-made indentation, which stops matching once the first
  // line is aligned by measurement. Re-indent them to the column the text starts in.
  const std::string continuation = "\n" + std::string(2 + width + 3, ' ');

  // Built whole and written once: the terminal steps around the live region per write, and the help is
  // one thing to read rather than a line at a time.
  std::string out_text = "Commands:\n";
  for (const auto& row : rows) {
    std::string text = row.second;
    for (std::size_t nl = text.find('\n'); nl != std::string::npos; nl = text.find('\n', nl + continuation.size())) {
      std::size_t end = text.find_first_not_of(" \t", nl + 1);
      if (end == std::string::npos) {
        text.erase(nl);
        break;
      }
      text.replace(nl, end - nl, continuation);
    }
    out_text += fmt::format("  {:<{}}   {}\n", row.first, width, text);
  }
  if (edited) {
    out_text += "\nUp/Down walk the history, Tab completes, and the usual line editing works.\n";
  }
  out.write(out_text);
}
