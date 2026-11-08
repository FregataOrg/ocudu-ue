// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "receiver/ofh_multi_sector_frame_dispatcher.h"
#include "ocudu/ofh/ethernet/ethernet_shared_receiver_hub.h"
#include "ocudu/ofh/ofh_factories.h"
#include "ocudu/ofh/ofh_sector_executor_mapper.h"

#ifdef DPDK_FOUND
#include "ethernet/dpdk/dpdk_ethernet_receiver.h"
#include "ocudu/ofh/ethernet/dpdk/dpdk_ethernet_factories.h"
#include "ocudu/ofh/ethernet/dpdk/dpdk_ethernet_port_registry.h"
#include "ocudu/support/ocudu_assert.h"
#endif

using namespace ocudu;

#ifdef DPDK_FOUND

namespace {

/// Returns the positions of the cells that share the DPDK interface of the cell at the given position, or an empty
/// list when the cell does not share its interface with any other cell.
std::vector<unsigned>
find_cells_sharing_dpdk_interface(const std::vector<ofh::sector_configuration>& sector_configs,
                                  const std::vector<ofh::sector_dependencies>&  sector_dependencies,
                                  unsigned                                      first_position)
{
  std::vector<unsigned> group{first_position};

  const ofh::sector_configuration& first = sector_configs[first_position];
  for (unsigned i = first_position + 1, e = sector_configs.size(); i != e; ++i) {
    const ofh::sector_configuration& sector = sector_configs[i];
    if (sector.uses_dpdk && sector.interface == first.interface &&
        !sector_dependencies[i].eth_transmitter.has_value() && !sector_dependencies[i].eth_receiver.has_value()) {
      group.push_back(i);
    }
  }

  if (group.size() == 1) {
    group.clear();
  }

  return group;
}

} // namespace

void ocudu::ofh::create_shared_dpdk_ethernet_connections(const std::vector<sector_configuration>& sector_configs,
                                                         std::vector<sector_dependencies>&        sector_dependencies,
                                                         ocudulog::basic_logger&                  logger)
{
  ocudu_assert(sector_configs.size() == sector_dependencies.size(),
               "The number of sector configurations '{}' and sector dependencies '{}' do not match",
               sector_configs.size(),
               sector_dependencies.size());

  ether::dpdk_port_registry port_registry;

  for (unsigned i = 0, e = sector_configs.size(); i != e; ++i) {
    const sector_configuration& sector = sector_configs[i];

    // Only group the DPDK cells that share their interface with another cell and carry no injected connections.
    if (!sector.uses_dpdk || sector_dependencies[i].eth_transmitter.has_value() ||
        sector_dependencies[i].eth_receiver.has_value()) {
      continue;
    }

    std::vector<unsigned> group = find_cells_sharing_dpdk_interface(sector_configs, sector_dependencies, i);
    if (group.empty()) {
      continue;
    }

    // Initialize the shared port once, with one transmission queue per attached cell.
    ether::dpdk_port_config port_cfg;
    port_cfg.id                           = sector.interface;
    port_cfg.is_promiscuous_mode_enabled  = sector.is_promiscuous_mode_enabled;
    port_cfg.is_link_status_check_enabled = sector.is_link_status_check_enabled;
    port_cfg.mtu_size                     = sector.mtu_size;

    std::shared_ptr<ether::dpdk_port_context> port = port_registry.get_or_create(port_cfg, group.size());

    // The dispatcher classifies the frames received on the shared port by MAC address pair and eAxC identifier. In
    // reception, the destination address is the DU address and the source address is the RU address.
    std::vector<ofh::sector_reception_info> reception_infos;
    reception_infos.reserve(group.size());
    for (unsigned position : group) {
      const sector_configuration& cell = sector_configs[position];

      ofh::sector_reception_info info;
      info.mac_dst_address = cell.mac_src_address;
      info.mac_src_address = cell.mac_dst_address;
      info.ul_eaxc         = cell.ul_eaxc;
      info.prach_eaxc      = cell.prach_eaxc;
      reception_infos.push_back(std::move(info));
    }

    auto dispatcher = std::make_shared<ofh::multi_sector_frame_dispatcher>(std::move(reception_infos), logger);

    // The polling loop of the shared port runs on the txrx executor of the first cell of the group.
    auto receiver = std::make_unique<ether::dpdk_receiver_impl>(
        sector_dependencies[group.front()].exec_mapper.get_txrx_executor(), port, logger, sector.are_metrics_enabled);

    auto hub = std::make_shared<ether::shared_receiver_hub>(std::move(receiver), dispatcher, *dispatcher);

    logger.info("Cells sharing the fronthaul interface '{}':", sector.interface);
    for (unsigned position = 0, end = group.size(); position != end; ++position) {
      sector_dependencies[group[position]].eth_transmitter =
          ether::create_dpdk_port_transmitter(port, sector_configs[group[position]].are_metrics_enabled, logger);
      sector_dependencies[group[position]].eth_receiver = std::make_unique<ether::shared_port_receiver>(hub, position);

      logger.info("  Cell '{}' using the transmission queue '{}'", sector_configs[group[position]].sector_id, position);
    }
  }
}

#else

void ocudu::ofh::create_shared_dpdk_ethernet_connections(const std::vector<sector_configuration>&,
                                                         std::vector<sector_dependencies>&,
                                                         ocudulog::basic_logger&)
{
  // Sharing a fronthaul interface requires DPDK.
}

#endif
