// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ofh_multi_sector_frame_dispatcher.h"
#include "ocudu/adt/format.h"
#include "ocudu/ofh/ethernet/ethernet_properties.h"
#include <algorithm>
#include <optional>

using namespace ocudu;
using namespace ofh;

namespace {

/// Size in bytes of the destination and source MAC address fields of an Ethernet frame.
constexpr unsigned ETH_MAC_ADDRESSES_SIZE = 2 * ether::ETH_ADDR_LEN;

/// Offset of the EtherType field of an Ethernet frame.
constexpr unsigned ETH_ETHERTYPE_OFFSET = ether::ETH_ADDR_LEN * 2;

/// Size in bytes of a VLAN tag, as per IEEE 802.1Q.
constexpr unsigned VLAN_TAG_SIZE = 4;

/// Tag Protocol Identifier of a VLAN tag, as per IEEE 802.1Q.
constexpr uint16_t VLAN_TPID = 0x8100;

/// Size in bytes of the eCPRI common header, as per the eCPRI specification.
constexpr unsigned ECPRI_COMMON_HEADER_SIZE = 4;

/// Reads a big endian unsigned 16-bit value at the given offset of the given frame.
uint16_t read_u16_be(span<const uint8_t> frame, unsigned offset)
{
  return static_cast<uint16_t>((frame[offset] << 8U) | frame[offset + 1]);
}

/// \brief Peeks the eCPRI pc_id of the given frame, skipping one optional VLAN tag.
///
/// Returns the pc_id when the frame carries an eCPRI message, otherwise an invalid value.
std::optional<unsigned> peek_ecpri_pc_id(span<const uint8_t> frame)
{
  unsigned ethertype_offset = ETH_ETHERTYPE_OFFSET;

  // The frame must carry the EtherType and, when it is a VLAN tag, the tag payload with the encapsulated EtherType.
  constexpr unsigned ETH_ETHERTYPE_SIZE  = 2U;
  constexpr unsigned VLAN_ETHTYPE_OFFSET = ETH_ETHERTYPE_OFFSET + ETH_ETHERTYPE_SIZE + VLAN_TAG_SIZE;
  if (frame.size() < VLAN_ETHTYPE_OFFSET) {
    return std::nullopt;
  }

  // Skip one optional VLAN tag.
  if (read_u16_be(frame, ethertype_offset) == VLAN_TPID) {
    ethertype_offset += VLAN_TAG_SIZE;
  }

  // The pc_id follows the eCPRI common header.
  constexpr unsigned pc_id_offset = 2U + ECPRI_COMMON_HEADER_SIZE;
  if (frame.size() < ethertype_offset + pc_id_offset + 2U) {
    return std::nullopt;
  }

  if (read_u16_be(frame, ethertype_offset) != ether::ECPRI_ETH_TYPE) {
    return std::nullopt;
  }

  return read_u16_be(frame, ethertype_offset + pc_id_offset);
}

} // namespace

multi_sector_frame_dispatcher::multi_sector_frame_dispatcher(std::vector<sector_reception_info> sectors_,
                                                             ocudulog::basic_logger&            logger_) :
  logger(logger_), sectors(std::move(sectors_))
{
  ocudu_assert(!sectors.empty(), "Invalid number of cells sharing the fronthaul interface");
  ocudu_assert(sectors.size() <= MAX_NOF_CELLS_SHARING_INTERFACE,
               "Up to '{}' cells can share the fronthaul interface",
               MAX_NOF_CELLS_SHARING_INTERFACE);

  for (auto& slot : notifiers) {
    slot.store(nullptr, std::memory_order_relaxed);
  }
}

void multi_sector_frame_dispatcher::on_new_frame(ether::unique_rx_buffer buffer)
{
  span<const uint8_t> frame = buffer.data();
  if (frame.size() < ETH_MAC_ADDRESSES_SIZE) {
    logger.debug("Dropped a received Ethernet frame of '{}' bytes that is too short to carry MAC addresses",
                 frame.size());
    nof_unmatched_mac_frames_.fetch_add(1, std::memory_order_relaxed);

    return;
  }

  ether::mac_address mac_dst_address;
  ether::mac_address mac_src_address;
  std::copy(frame.begin(), frame.begin() + ether::ETH_ADDR_LEN, mac_dst_address.begin());
  std::copy(frame.begin() + ether::ETH_ADDR_LEN, frame.begin() + ETH_MAC_ADDRESSES_SIZE, mac_src_address.begin());

  // Find the cells expecting the MAC address pair of the frame.
  unsigned cell_position  = INVALID_CELL_POSITION;
  unsigned nof_candidates = 0;
  for (unsigned i = 0, end = sectors.size(); i != end; ++i) {
    if (sectors[i].mac_dst_address == mac_dst_address && sectors[i].mac_src_address == mac_src_address) {
      ++nof_candidates;
      cell_position = i;
    }
  }

  if (nof_candidates == 0) {
    logger.debug("Dropped a received Ethernet frame as the MAC address pair matches no cell of the shared interface");
    nof_unmatched_mac_frames_.fetch_add(1, std::memory_order_relaxed);

    return;
  }

  // Several cells share the MAC address pair: demultiplex by the eAxC identifier carried in the eCPRI header.
  if (nof_candidates > 1) {
    auto pc_id = peek_ecpri_pc_id(frame);
    if (!pc_id) {
      logger.debug("Dropped a received Ethernet frame as the eAxC identifier could not be peeked");
      nof_unmatched_eaxc_frames_.fetch_add(1, std::memory_order_relaxed);

      return;
    }

    unsigned nof_eaxc_candidates = 0;
    for (unsigned i = 0, end = sectors.size(); i != end; ++i) {
      const sector_reception_info& sector = sectors[i];
      if (sector.mac_dst_address != mac_dst_address || sector.mac_src_address != mac_src_address) {
        continue;
      }
      if (std::find(sector.ul_eaxc.begin(), sector.ul_eaxc.end(), *pc_id) != sector.ul_eaxc.end() ||
          std::find(sector.prach_eaxc.begin(), sector.prach_eaxc.end(), *pc_id) != sector.prach_eaxc.end()) {
        ++nof_eaxc_candidates;
        cell_position = i;
      }
    }

    if (nof_eaxc_candidates != 1) {
      logger.debug("Dropped a received Ethernet frame as the eAxC identifier '{}' matches no unique cell", *pc_id);
      nof_unmatched_eaxc_frames_.fetch_add(1, std::memory_order_relaxed);

      return;
    }
  }

  auto* notifier = notifiers[cell_position].load(std::memory_order_acquire);
  if (notifier == nullptr) {
    logger.debug("Dropped a received Ethernet frame as the notifier of the cell at position '{}' is not registered",
                 cell_position);
    nof_unregistered_cell_frames_.fetch_add(1, std::memory_order_relaxed);

    return;
  }

  notifier->on_new_frame(std::move(buffer));
}

void multi_sector_frame_dispatcher::attach_notifier(unsigned cell_position, ether::frame_notifier& notifier)
{
  ocudu_assert(cell_position < sectors.size(),
               "The cell position '{}' exceeds the number of cells '{}' sharing the fronthaul interface",
               cell_position,
               sectors.size());

  notifiers[cell_position].store(&notifier, std::memory_order_release);
}

void multi_sector_frame_dispatcher::detach_notifier(unsigned cell_position)
{
  ocudu_assert(cell_position < sectors.size(),
               "The cell position '{}' exceeds the number of cells '{}' sharing the fronthaul interface",
               cell_position,
               sectors.size());

  notifiers[cell_position].store(nullptr, std::memory_order_release);
}
