// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ethernet/ethernet_controller.h"
#include "ocudu/ofh/ethernet/ethernet_frame_notifier.h"
#include "ocudu/ofh/ethernet/ethernet_frame_notifier_registry.h"
#include "ocudu/ofh/ethernet/ethernet_receiver.h"
#include "ocudu/support/ocudu_assert.h"
#include <memory>
#include <mutex>
#include <utility>

namespace ocudu {
namespace ether {

/// \brief Shared Ethernet receiver of a fronthaul port used by several cells.
///
/// Owns the single receiver of the port and the notifier the receiver dispatches the frames to. The cells attached to
/// the port register their notifiers through the given registry. The polling loop of the port runs while at least one
/// cell is attached; detaching a cell stops the polling loop, so that no frame dispatch is in flight while the
/// registered notifiers change, while attaching a cell does not disturb the running loop.
class shared_receiver_hub
{
public:
  /// \brief Creates a hub serving the cells of one shared port.
  ///
  /// The dispatch notifier receives every frame of the port, typically a dispatcher routing the frames to the cells.
  /// The registry tracks the frame notifier of every cell.
  shared_receiver_hub(std::unique_ptr<receiver>       port_receiver_,
                      std::shared_ptr<frame_notifier> dispatch_notifier_,
                      frame_notifier_registry&        notifier_registry_) :
    port_receiver(std::move(port_receiver_)),
    dispatch_notifier(std::move(dispatch_notifier_)),
    registry(&notifier_registry_)
  {
    ocudu_assert(port_receiver, "Invalid Ethernet receiver");
    ocudu_assert(dispatch_notifier, "Invalid dispatch notifier");
  }

  /// Stops the polling loop of the port.
  ~shared_receiver_hub() { stop_polling(); }

  shared_receiver_hub(const shared_receiver_hub&)            = delete;
  shared_receiver_hub& operator=(const shared_receiver_hub&) = delete;

  /// \brief Attaches the cell notifier at the given position and starts the polling loop when it is not running.
  ///
  /// Publishing a notifier into a free slot does not disturb the dispatch of the already attached cells, so the
  /// polling loop keeps running while a cell attaches.
  void attach(unsigned cell_position, frame_notifier& cell_notifier)
  {
    const std::lock_guard<std::mutex> lock(mutex);

    registry->attach_notifier(cell_position, cell_notifier);
    ++nof_attached_cells;

    if (!poller_running) {
      start_polling();
    }
  }

  /// \brief Detaches the cell notifier at the given position and stops the polling loop when no cell remains
  /// attached.
  ///
  /// Detaching stops the polling loop before the registered notifiers change: a frame dispatched to a notifier that
  /// is concurrently deregistered could otherwise reach an object that is being stopped. The frames of the other
  /// cells are not dispatched while the loop is stopped; the loop restarts as soon as the notifier is detached, so
  /// the interruption is bounded by the stop of one polling iteration.
  void detach(unsigned cell_position)
  {
    const std::lock_guard<std::mutex> lock(mutex);

    if (nof_attached_cells == 0) {
      return;
    }

    // Stop the polling loop before changing the registered notifiers. The stop blocks until the loop exits, so no
    // frame dispatch is in flight when the notifiers of the cells change.
    stop_polling();
    registry->detach_notifier(cell_position);
    --nof_attached_cells;

    // Restart the polling loop while any cell remains attached.
    if (nof_attached_cells > 0) {
      start_polling();
    }
  }

  /// Returns the metrics collector of the shared receiver or nullptr if metrics are disabled.
  receiver_metrics_collector* get_metrics_collector() { return port_receiver->get_metrics_collector(); }

private:
  /// Starts the polling loop of the port.
  void start_polling()
  {
    port_receiver->get_operation_controller().start(*dispatch_notifier);
    poller_running = true;
  }

  /// Stops the polling loop of the port.
  void stop_polling()
  {
    if (poller_running) {
      port_receiver->get_operation_controller().stop();
      poller_running = false;
    }
  }

  std::mutex                      mutex;
  std::unique_ptr<receiver>       port_receiver;
  std::shared_ptr<frame_notifier> dispatch_notifier;
  frame_notifier_registry*        registry;
  bool                            poller_running     = false;
  unsigned                        nof_attached_cells = 0;
};

/// \brief Ethernet receiver of a cell attached to a port shared with other cells.
///
/// Registers the cell notifier with the shared receiver hub on start and deregisters it on stop. The polling loop of
/// the port runs while at least one cell is attached.
class shared_port_receiver : public receiver, private receiver_operation_controller
{
public:
  shared_port_receiver(std::shared_ptr<shared_receiver_hub> hub_, unsigned cell_position_) :
    hub(std::move(hub_)), cell_position(cell_position_)
  {
    ocudu_assert(hub, "Invalid shared receiver hub");
  }

  /// Detaches the cell notifier when it is still attached.
  ~shared_port_receiver() override { detach(); }

  // See interface for documentation.
  receiver_operation_controller& get_operation_controller() override { return *this; }

  // See interface for documentation.
  receiver_metrics_collector* get_metrics_collector() override { return hub->get_metrics_collector(); }

private:
  // See interface for documentation.
  void start(frame_notifier& notifier) override
  {
    ocudu_assert(!attached, "The receiver of the cell at position '{}' is already started", cell_position);

    attached = true;
    hub->attach(cell_position, notifier);
  }

  // See interface for documentation.
  void stop() override { detach(); }

  /// Detaches the cell notifier from the shared receiver hub.
  void detach()
  {
    if (!attached) {
      return;
    }

    attached = false;
    hub->detach(cell_position);
  }

  std::shared_ptr<shared_receiver_hub> hub;
  unsigned                             cell_position;
  bool                                 attached = false;
};

} // namespace ether
} // namespace ocudu
