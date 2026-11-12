// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/cmdline/cmdline.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/executors/task_worker.h"
#include "ocudu/support/io/io_broker.h"
#include <gtest/gtest.h>
#include <unistd.h>

using namespace ocudu;
using namespace ocudu::app_services;

namespace {

class recording_io_broker : public io_broker
{
public:
  bool            registered                  = false;
  bool            input_ready_on_registration = false;
  bool            reject_registration         = false;
  std::thread::id registration_thread;
  std::thread::id unregistration_thread;

  subscriber register_fd(unique_fd fd, task_executor&, recv_callback_t handler, error_callback_t) override
  {
    registration_thread = std::this_thread::get_id();
    if (reject_registration) {
      return {};
    }
    registered = true;
    if (input_ready_on_registration) {
      handler();
    }
    return subscriber(*this, fd.value());
  }

private:
  bool unregister_fd(int, std::promise<bool>* completed) override
  {
    registered            = false;
    unregistration_thread = std::this_thread::get_id();
    if (completed) {
      completed->set_value(true);
    }
    return true;
  }
};

class probe_command : public cmdline_command
{
public:
  explicit probe_command(bool& destroyed_) : destroyed(destroyed_) {}
  ~probe_command() override { destroyed = true; }

  std::string_view get_name() const override { return "probe"; }
  std::string_view get_description() const override { return ": prints a test marker"; }
  void             execute(span<const std::string>) override { fmt::print("command executed\n"); }

private:
  bool& destroyed;
};

class cmdline_test : public testing::Test
{
protected:
  void SetUp() override
  {
    original_stdin = unique_fd(::dup(STDIN_FILENO));
    ASSERT_TRUE(original_stdin.is_open());
    int pipe_fds[2];
    ASSERT_EQ(::pipe(pipe_fds), 0);
    input_read  = unique_fd(pipe_fds[0]);
    input_write = unique_fd(pipe_fds[1]);
    ASSERT_NE(::dup2(input_read.value(), STDIN_FILENO), -1);
    testing::internal::CaptureStdout();
    capturing = true;
  }

  void TearDown() override
  {
    if (capturing) {
      testing::internal::GetCapturedStdout();
    }
    EXPECT_NE(::dup2(original_stdin.value(), STDIN_FILENO), -1);
  }

  std::string output()
  {
    capturing = false;
    return testing::internal::GetCapturedStdout();
  }

  cmdline_config          cfg{.app_name = "test", .log_filename = "stdout"};
  recording_io_broker     broker;
  task_worker             worker{"console_test", 16};
  task_worker_executor    executor{worker};
  ocudulog::basic_logger& logger = ocudulog::fetch_basic_logger("CMDLINE_TEST");

private:
  unique_fd original_stdin;
  unique_fd input_read;

protected:
  unique_fd input_write;

private:
  bool capturing = false;
};

TEST_F(cmdline_test, construction_does_not_enable_input_or_announce_startup)
{
  {
    cmdline service(cfg, broker, executor, logger);
    EXPECT_FALSE(broker.registered);
  }
  EXPECT_TRUE(output().empty());
}

TEST_F(cmdline_test, startup_banner_precedes_commands_already_waiting_on_stdin)
{
  bool command_destroyed = false;
  {
    cmdline                                       service(cfg, broker, executor, logger);
    std::vector<std::unique_ptr<cmdline_command>> commands;
    commands.push_back(std::make_unique<probe_command>(command_destroyed));
    service.add_commands(commands);
    EXPECT_FALSE(commands.front());

    const std::string line = "probe\n";
    ASSERT_EQ(::write(input_write.value(), line.data(), line.size()), static_cast<ssize_t>(line.size()));
    broker.input_ready_on_registration = true;
    {
      auto session = service.start();
      EXPECT_TRUE(broker.registered);
      EXPECT_EQ(broker.registration_thread, worker.get_id());
    }
    EXPECT_FALSE(broker.registered);
    EXPECT_EQ(broker.unregistration_thread, worker.get_id());
    EXPECT_FALSE(command_destroyed);
  }
  EXPECT_TRUE(command_destroyed);
  const std::string text = output();
  ASSERT_NE(text.find("==== test started ==="), std::string::npos);
  ASSERT_NE(text.find("command executed"), std::string::npos);
  EXPECT_LT(text.find("Type <h> to view help"), text.find("command executed"));
  EXPECT_LT(text.find("command executed"), text.find("Stopping..."));
  EXPECT_EQ(text.find("Logfile stored in stdout"), std::string::npos);
}

TEST_F(cmdline_test, session_shutdown_precedes_application_teardown_and_preserves_the_writer)
{
  {
    cmdline service(cfg, broker, executor, logger);
    {
      auto session = service.start();
    }
    service.get_writer().write("application teardown");
  }
  const std::string text = output();
  ASSERT_NE(text.find("Stopping..."), std::string::npos);
  ASSERT_NE(text.find("application teardown"), std::string::npos);
  EXPECT_LT(text.find("Stopping..."), text.find("application teardown"));
  EXPECT_EQ(text.find("Stopping...", text.find("Stopping...") + 1), std::string::npos);
}

TEST_F(cmdline_test, unavailable_input_keeps_application_banners)
{
  broker.reject_registration = true;
  {
    cmdline service(cfg, broker, executor, logger);
    auto    session = service.start();
    EXPECT_FALSE(broker.registered);
  }
  const std::string text = output();
  EXPECT_NE(text.find("==== test started ==="), std::string::npos);
  EXPECT_NE(text.find("Stopping..."), std::string::npos);
}

} // namespace
