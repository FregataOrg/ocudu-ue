// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "../../../../lib/ofh/receiver/ofh_multi_sector_frame_dispatcher.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/ofh/ethernet/ethernet_properties.h"
#include <gtest/gtest.h>
#include <vector>

using namespace ocudu;
using namespace ofh;

namespace {

/// Receive buffer holding a span of bytes, used to feed frames to the dispatcher under test.
class span_rx_buffer : public ether::rx_buffer
{
public:
  explicit span_rx_buffer(span<const uint8_t> bytes) : data_(bytes) {}

  // See interface for documentation.
  span<const uint8_t> data() const override { return data_; }

private:
  span<const uint8_t> data_;
};

/// Frame notifier that counts the received frames.
class frame_notifier_spy : public ether::frame_notifier
{
public:
  // See interface for documentation.
  void on_new_frame(ether::unique_rx_buffer buffer) override { ++nof_frames; }

  /// Returns the number of notified frames.
  unsigned nof_notified_frames() const { return nof_frames; }

private:
  unsigned nof_frames = 0;
};

constexpr ether::mac_address cell_du_mac = {0x00, 0x11, 0x22, 0x33, 0x00, 0x77};
constexpr ether::mac_address ru_mac0     = {0x70, 0xb3, 0xd5, 0xe1, 0x5b, 0x06};
constexpr ether::mac_address ru_mac1     = {0x70, 0xb3, 0xd5, 0xe1, 0x5b, 0x07};

/// Builds an eCPRI Ethernet frame sent by the given RU to the given DU, optionally carrying a VLAN tag, with the
/// given eAxC identifier in the eCPRI header.
std::vector<uint8_t>
build_ecpri_frame(ether::mac_address dst, ether::mac_address src, unsigned pc_id, bool vlan_tagged = false)
{
  std::vector<uint8_t> frame;
  frame.insert(frame.end(), dst.begin(), dst.end());
  frame.insert(frame.end(), src.begin(), src.end());

  auto push_u16 = [&frame](uint16_t value) {
    frame.push_back((value >> 8U) & 0xffU);
    frame.push_back(value & 0xffU);
  };

  if (vlan_tagged) {
    push_u16(0x8100);
    push_u16(5);
  }
  push_u16(ether::ECPRI_ETH_TYPE);
  // eCPRI common header: protocol version and reserved bits, message type and payload size.
  frame.push_back(0x10);
  frame.push_back(0x00);
  push_u16(0x0008);
  // eCPRI real-time control data: pc_id and sequence identifier.
  push_u16(pc_id);
  push_u16(0);
  // Payload.
  frame.push_back(0xaa);
  frame.push_back(0xbb);

  return frame;
}

/// Builds the reception information of a cell with the given RU address and eAxC identifier lists.
sector_reception_info make_reception_info(ether::mac_address ru_mac)
{
  sector_reception_info info;
  info.mac_dst_address = cell_du_mac;
  info.mac_src_address = ru_mac;

  return info;
}

class multi_sector_frame_dispatcher_fixture : public ::testing::Test
{
protected:
  ocudulog::basic_logger&                        logger = ocudulog::fetch_basic_logger("TEST", false);
  frame_notifier_spy                             spy0;
  frame_notifier_spy                             spy1;
  std::unique_ptr<multi_sector_frame_dispatcher> dispatcher;

  void attach_spies()
  {
    dispatcher->attach_notifier(0, spy0);
    dispatcher->attach_notifier(1, spy1);
  }

  void dispatch(std::vector<uint8_t> frame)
  {
    dispatcher->on_new_frame(ether::unique_rx_buffer(span_rx_buffer(frame)));
  }
};

} // namespace

TEST_F(multi_sector_frame_dispatcher_fixture, frame_with_matching_mac_pair_is_dispatched)
{
  dispatcher = std::make_unique<multi_sector_frame_dispatcher>(
      std::vector<sector_reception_info>{make_reception_info(ru_mac0), make_reception_info(ru_mac1)}, logger);
  attach_spies();

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 0));

  ASSERT_EQ(1U, spy0.nof_notified_frames());
  ASSERT_EQ(0U, spy1.nof_notified_frames());
  EXPECT_EQ(0U, dispatcher->nof_unmatched_mac_frames());
  EXPECT_EQ(0U, dispatcher->nof_unmatched_eaxc_frames());
  EXPECT_EQ(0U, dispatcher->nof_unregistered_cell_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, frame_with_unknown_mac_pair_is_dropped)
{
  dispatcher = std::make_unique<multi_sector_frame_dispatcher>(
      std::vector<sector_reception_info>{make_reception_info(ru_mac0)}, logger);
  dispatcher->attach_notifier(0, spy0);

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac1, 0));

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(1U, dispatcher->nof_unmatched_mac_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, frame_shorter_than_mac_addresses_is_dropped)
{
  dispatcher = std::make_unique<multi_sector_frame_dispatcher>(
      std::vector<sector_reception_info>{make_reception_info(ru_mac0)}, logger);
  dispatcher->attach_notifier(0, spy0);

  dispatch({0x00, 0x01, 0x02});

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(1U, dispatcher->nof_unmatched_mac_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, frames_sharing_mac_pair_are_demultiplexed_by_eaxc)
{
  sector_reception_info cell0 = make_reception_info(ru_mac0);
  cell0.ul_eaxc               = {eaxc_id_t{0}, eaxc_id_t{1}};
  sector_reception_info cell1 = make_reception_info(ru_mac0);
  cell1.ul_eaxc               = {eaxc_id_t{16}, eaxc_id_t{17}};

  dispatcher =
      std::make_unique<multi_sector_frame_dispatcher>(std::vector<sector_reception_info>{cell0, cell1}, logger);
  attach_spies();

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 0));
  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 16));
  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 1));
  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 17));

  EXPECT_EQ(2U, spy0.nof_notified_frames());
  EXPECT_EQ(2U, spy1.nof_notified_frames());
  EXPECT_EQ(0U, dispatcher->nof_unmatched_eaxc_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, prach_eaxc_demultiplexes_frames_sharing_mac_pair)
{
  sector_reception_info cell0 = make_reception_info(ru_mac0);
  cell0.ul_eaxc               = {eaxc_id_t{0}};
  sector_reception_info cell1 = make_reception_info(ru_mac0);
  cell1.prach_eaxc            = {eaxc_id_t{4}};

  dispatcher =
      std::make_unique<multi_sector_frame_dispatcher>(std::vector<sector_reception_info>{cell0, cell1}, logger);
  attach_spies();

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 0));
  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 4));

  EXPECT_EQ(1U, spy0.nof_notified_frames());
  EXPECT_EQ(1U, spy1.nof_notified_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, frame_with_unknown_eaxc_sharing_mac_pair_is_dropped)
{
  sector_reception_info cell0 = make_reception_info(ru_mac0);
  cell0.ul_eaxc               = {eaxc_id_t{0}};
  sector_reception_info cell1 = make_reception_info(ru_mac0);
  cell1.ul_eaxc               = {eaxc_id_t{16}};

  dispatcher =
      std::make_unique<multi_sector_frame_dispatcher>(std::vector<sector_reception_info>{cell0, cell1}, logger);
  attach_spies();

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 32));

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(0U, spy1.nof_notified_frames());
  EXPECT_EQ(1U, dispatcher->nof_unmatched_eaxc_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, vlan_tagged_frame_is_demultiplexed_by_eaxc)
{
  sector_reception_info cell0 = make_reception_info(ru_mac0);
  cell0.ul_eaxc               = {eaxc_id_t{0}};
  sector_reception_info cell1 = make_reception_info(ru_mac0);
  cell1.ul_eaxc               = {eaxc_id_t{16}};

  dispatcher =
      std::make_unique<multi_sector_frame_dispatcher>(std::vector<sector_reception_info>{cell0, cell1}, logger);
  attach_spies();

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 16, true));

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(1U, spy1.nof_notified_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, frame_without_registered_notifier_is_dropped)
{
  dispatcher = std::make_unique<multi_sector_frame_dispatcher>(
      std::vector<sector_reception_info>{make_reception_info(ru_mac0), make_reception_info(ru_mac1)}, logger);
  dispatcher->attach_notifier(1, spy1);

  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 0));

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(0U, spy1.nof_notified_frames());
  EXPECT_EQ(1U, dispatcher->nof_unregistered_cell_frames());
}

TEST_F(multi_sector_frame_dispatcher_fixture, detached_notifier_no_longer_receives_frames)
{
  dispatcher = std::make_unique<multi_sector_frame_dispatcher>(
      std::vector<sector_reception_info>{make_reception_info(ru_mac0), make_reception_info(ru_mac1)}, logger);
  attach_spies();

  dispatcher->detach_notifier(0);
  dispatch(build_ecpri_frame(cell_du_mac, ru_mac0, 0));

  EXPECT_EQ(0U, spy0.nof_notified_frames());
  EXPECT_EQ(1U, dispatcher->nof_unregistered_cell_frames());
}
