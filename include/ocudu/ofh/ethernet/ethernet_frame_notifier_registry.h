// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

namespace ocudu {
namespace ether {

class frame_notifier;

/// \brief Registry of the frame notifiers of the cells sharing one Ethernet receiver.
///
/// Allows the cells attached to a shared receiver to register and deregister their frame notifiers at runtime, so
/// that the frames received on the shared port are dispatched to the cell they belong to.
class frame_notifier_registry
{
public:
  /// Default destructor.
  virtual ~frame_notifier_registry() = default;

  /// Registers the frame notifier of the cell at the given position.
  virtual void attach_notifier(unsigned cell_position, frame_notifier& notifier) = 0;

  /// Deregisters the frame notifier of the cell at the given position.
  virtual void detach_notifier(unsigned cell_position) = 0;
};

} // namespace ether
} // namespace ocudu
