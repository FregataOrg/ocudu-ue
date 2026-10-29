// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/mac/phy_cell_capabilities.h"
#include "ocudu/support/ocudu_assert.h"
#include <atomic>

namespace ocudu {
namespace fapi_adaptor {

/// \brief Capabilities that the physical layer reported for one cell.
///
/// Written once when the PARAM.response of the cell arrives, and read afterwards. The cell is configured before it
/// is activated, so a reader that runs after the cell activation observes the reported capabilities.
///
/// \remark The store holds the capabilities in the form the MAC declares, so that no FAPI type crosses into the MAC.
class phy_capability_store
{
public:
  /// Stores the given capabilities.
  void store(const phy_cell_capabilities& caps_)
  {
    caps = caps_;
    populated.store(true, std::memory_order_release);
  }

  /// Returns true if the physical layer reported its capabilities.
  bool is_populated() const { return populated.load(std::memory_order_acquire); }

  /// \brief Returns the reported capabilities.
  ///
  /// The capabilities must have been reported.
  const phy_cell_capabilities& get() const
  {
    ocudu_assert(is_populated(), "Capabilities read before the PARAM.response was received");
    return caps;
  }

private:
  phy_cell_capabilities caps;
  std::atomic<bool>     populated = {false};
};

} // namespace fapi_adaptor
} // namespace ocudu
