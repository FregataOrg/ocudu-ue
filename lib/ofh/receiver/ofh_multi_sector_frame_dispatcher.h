// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/static_vector.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ocudulog/logger.h"
#include "ocudu/ofh/ethernet/ethernet_frame_notifier.h"
#include "ocudu/ofh/ethernet/ethernet_frame_notifier_registry.h"
#include "ocudu/ofh/ethernet/ethernet_mac_address.h"
#include "ocudu/ofh/ofh_constants.h"
#include <array>
#include <atomic>
#include <vector>

namespace ocudu {
namespace ofh {

/// Reception description of a cell attached to a shared fronthaul interface.
struct sector_reception_info {
  /// Media Access Control destination address expected by the cell, the DU address.
  ether::mac_address mac_dst_address;
  /// Media Access Control source address expected by the cell, the RU address.
  ether::mac_address mac_src_address;
  /// Uplink eAxC identifiers of the cell.
  static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC> ul_eaxc;
  /// PRACH eAxC identifiers of the cell.
  static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC> prach_eaxc;
};

/// \brief Frame dispatcher of the cells sharing one fronthaul Ethernet receiver.
///
/// Classifies every received frame by the expected MAC address pair of the cells and, when several cells share the
/// same MAC address pair, by the eCPRI eAxC identifier, and forwards the frame to the notifier of the matching cell.
/// Frames that match no cell are counted and dropped. The notifiers of the cells are registered at runtime, before
/// the cells start to receive frames.
class multi_sector_frame_dispatcher : public ether::frame_notifier, public ether::frame_notifier_registry
{
public:
  /// \brief Creates a dispatcher for the cells described by the given reception information.
  ///
  /// The position of every entry selects the notifier slot the corresponding cell registers with.
  multi_sector_frame_dispatcher(std::vector<sector_reception_info> sectors_, ocudulog::basic_logger& logger_);

  // See interface for documentation.
  void on_new_frame(ether::unique_rx_buffer buffer) override;

  // See interface for documentation.
  void attach_notifier(unsigned cell_position, ether::frame_notifier& notifier) override;

  // See interface for documentation.
  void detach_notifier(unsigned cell_position) override;

  /// Returns the number of frames dropped because the MAC address pair matched no cell.
  uint64_t nof_unmatched_mac_frames() const { return nof_unmatched_mac_frames_.load(std::memory_order_relaxed); }

  /// Returns the number of frames dropped because the eAxC identifier matched no cell sharing the MAC address pair.
  uint64_t nof_unmatched_eaxc_frames() const { return nof_unmatched_eaxc_frames_.load(std::memory_order_relaxed); }

  /// Returns the number of frames dropped because the notifier of the matching cell was not registered.
  uint64_t nof_unregistered_cell_frames() const
  {
    return nof_unregistered_cell_frames_.load(std::memory_order_relaxed);
  }

private:
  /// Position of a cell in the reception information list.
  static constexpr unsigned INVALID_CELL_POSITION = MAX_NOF_CELLS_SHARING_INTERFACE;

  ocudulog::basic_logger&            logger;
  std::vector<sector_reception_info> sectors;
  /// Notifiers of the cells, registered at runtime.
  std::array<std::atomic<ether::frame_notifier*>, MAX_NOF_CELLS_SHARING_INTERFACE> notifiers{};
  std::atomic<uint64_t>                                                            nof_unmatched_mac_frames_{0};
  std::atomic<uint64_t>                                                            nof_unmatched_eaxc_frames_{0};
  std::atomic<uint64_t>                                                            nof_unregistered_cell_frames_{0};
};

} // namespace ofh
} // namespace ocudu
