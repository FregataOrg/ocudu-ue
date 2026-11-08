// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/ofh/ethernet/ethernet_shared_receiver_hub.h"
#include <gtest/gtest.h>
#include <memory>

using namespace ocudu;
using namespace ether;

namespace {

/// Receiver double that counts the start and stop calls.
class receiver_double : public receiver, private receiver_operation_controller
{
public:
  // See interface for documentation.
  receiver_operation_controller& get_operation_controller() override { return *this; }

  // See interface for documentation.
  receiver_metrics_collector* get_metrics_collector() override { return nullptr; }

  /// Returns the number of start calls.
  unsigned nof_starts() const { return nof_starts_; }

  /// Returns the number of stop calls.
  unsigned nof_stops() const { return nof_stops_; }

  /// Returns the notifier of the last start call.
  frame_notifier* last_started_notifier() const { return last_started_notifier_; }

private:
  // See interface for documentation.
  void start(frame_notifier& notifier) override
  {
    ++nof_starts_;
    last_started_notifier_ = &notifier;
  }

  // See interface for documentation.
  void stop() override { ++nof_stops_; }

  unsigned        nof_starts_            = 0;
  unsigned        nof_stops_             = 0;
  frame_notifier* last_started_notifier_ = nullptr;
};

/// Registry double that records the attach and detach calls.
class notifier_registry_double : public frame_notifier_registry
{
public:
  // See interface for documentation.
  void attach_notifier(unsigned cell_position, frame_notifier& notifier) override
  {
    last_attached_position = static_cast<int>(cell_position);
    ++nof_attaches;
  }

  // See interface for documentation.
  void detach_notifier(unsigned cell_position) override
  {
    last_detached_position = static_cast<int>(cell_position);
    ++nof_detaches;
  }

  unsigned nof_attaches           = 0;
  unsigned nof_detaches           = 0;
  int      last_attached_position = -1;
  int      last_detached_position = -1;
};

/// Frame notifier double.
class notifier_double : public frame_notifier
{
  // See interface for documentation.
  void on_new_frame(unique_rx_buffer buffer) override {}
};

class shared_receiver_hub_fixture : public ::testing::Test
{
protected:
  notifier_double                  cell_notifier0;
  notifier_double                  cell_notifier1;
  notifier_double                  dispatch_notifier;
  receiver_double*                 rx;
  notifier_registry_double         registry;
  std::shared_ptr<notifier_double> dispatch_notifier_ptr;

  std::shared_ptr<shared_receiver_hub> build_hub()
  {
    auto receiver_ptr     = std::make_unique<receiver_double>();
    rx                    = receiver_ptr.get();
    dispatch_notifier_ptr = std::make_shared<notifier_double>(dispatch_notifier);

    return std::make_shared<shared_receiver_hub>(std::move(receiver_ptr), dispatch_notifier_ptr, registry);
  }
};

} // namespace

TEST_F(shared_receiver_hub_fixture, first_attach_starts_the_receiver_with_the_dispatch_notifier)
{
  auto hub = build_hub();

  hub->attach(0, cell_notifier0);

  EXPECT_EQ(1U, rx->nof_starts());
  EXPECT_EQ(0U, rx->nof_stops());
  EXPECT_EQ(dispatch_notifier_ptr.get(), rx->last_started_notifier());
  EXPECT_EQ(1U, registry.nof_attaches);
}

TEST_F(shared_receiver_hub_fixture, further_attach_does_not_restart_the_receiver)
{
  auto hub = build_hub();

  hub->attach(0, cell_notifier0);
  hub->attach(1, cell_notifier1);

  EXPECT_EQ(1U, rx->nof_starts());
  EXPECT_EQ(0U, rx->nof_stops());
}

TEST_F(shared_receiver_hub_fixture, detaching_one_cell_stops_and_restarts_the_receiver)
{
  auto hub = build_hub();
  hub->attach(0, cell_notifier0);
  hub->attach(1, cell_notifier1);

  hub->detach(0);

  EXPECT_EQ(2U, rx->nof_starts());
  EXPECT_EQ(1U, rx->nof_stops());
  EXPECT_EQ(1U, registry.nof_detaches);
  EXPECT_EQ(0, registry.last_detached_position);
}

TEST_F(shared_receiver_hub_fixture, detaching_the_last_cell_stops_the_receiver_without_restart)
{
  auto hub = build_hub();
  hub->attach(0, cell_notifier0);

  hub->detach(0);

  EXPECT_EQ(1U, rx->nof_starts());
  EXPECT_EQ(1U, rx->nof_stops());
  EXPECT_EQ(1U, registry.nof_detaches);
}

TEST_F(shared_receiver_hub_fixture, hub_destruction_stops_the_receiver)
{
  auto hub = build_hub();
  hub->attach(0, cell_notifier0);

  hub.reset();

  EXPECT_EQ(1U, rx->nof_stops());
}

TEST_F(shared_receiver_hub_fixture, stub_start_attaches_and_stop_detaches_the_cell)
{
  auto hub  = build_hub();
  auto stub = std::make_unique<shared_port_receiver>(hub, 0);

  stub->get_operation_controller().start(cell_notifier0);
  EXPECT_EQ(1U, rx->nof_starts());
  EXPECT_EQ(1U, registry.nof_attaches);

  stub->get_operation_controller().stop();
  EXPECT_EQ(1U, rx->nof_stops());
  EXPECT_EQ(1U, registry.nof_detaches);
}

TEST_F(shared_receiver_hub_fixture, stub_destruction_detaches_the_attached_cell)
{
  auto hub  = build_hub();
  auto stub = std::make_unique<shared_port_receiver>(hub, 0);

  stub->get_operation_controller().start(cell_notifier0);
  stub.reset();

  EXPECT_EQ(1U, rx->nof_stops());
  EXPECT_EQ(1U, registry.nof_detaches);
  EXPECT_EQ(0, registry.last_detached_position);
}

TEST_F(shared_receiver_hub_fixture, stub_metrics_collector_is_delegated_to_the_shared_receiver)
{
  auto                 hub = build_hub();
  shared_port_receiver stub(hub, 0);

  EXPECT_EQ(nullptr, stub.get_metrics_collector());
}
