// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/adt/format.h"
#include "ocudu/ofh/compression/compression_validator.h"
#include "ocudu/ofh/ethernet/ethernet_mac_address.h"
#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include <algorithm>
#include <string>
#include <vector>

using namespace ocudu;

static bool check_eaxc_id(ofh::eaxc_id_t eaxc)
{
  bool result = eaxc.value() <= ofh::MAX_EAXC_ID_VALUE;
  if (!result) {
    fmt::println(
        "Configured eAxC id '{}' is out of range. Valid range is [0-{}]", eaxc.value(), ofh::MAX_EAXC_ID_VALUE);
  }

  return result;
}

/// Returns true when no eAxC is repeated within a reception list.
///
/// A repeated eAxC resolves to the first matching position, so a duplicate entry never receives data.
static bool check_no_duplicate_eaxcs(const ofh::sector_configuration& config)
{
  auto check_list = [](span<const ofh::eaxc_id_t> eaxc_list, const char* name) {
    for (unsigned i = 0, e = eaxc_list.size(); i != e; ++i) {
      if (std::find(eaxc_list.begin() + (i + 1), eaxc_list.end(), eaxc_list[i]) != eaxc_list.end()) {
        fmt::println("eAxC id '{}' is repeated in the {} eAxC list", eaxc_list[i], name);

        return false;
      }
    }

    return true;
  };

  return check_list(config.prach_eaxc, "PRACH") && check_list(config.ul_eaxc, "uplink") &&
         check_list(config.dl_eaxc, "downlink");
}

/// Checks the eAxC identifiers of the sector configuration.
///
/// An eAxC shared by the uplink and PRACH lists is valid: an endpoint supporting mixed numerology can carry PUSCH and
/// PRACH on one eAxC, see O-RAN.WG4.CUS, clause 5.1.3.2.7.
static bool check_eaxcs_id(const ofh::sector_configuration& config)
{
  // Check PRACH eAxC.
  for (auto eaxc : config.prach_eaxc) {
    if (!check_eaxc_id(eaxc)) {
      return false;
    }
  }

  // Check uplink eAxCs.
  for (auto eaxc : config.ul_eaxc) {
    if (!check_eaxc_id(eaxc)) {
      return false;
    }
  }

  // Check downlink eAxCs.
  for (auto eaxc : config.dl_eaxc) {
    if (!check_eaxc_id(eaxc)) {
      return false;
    }
  }

  return check_no_duplicate_eaxcs(config);
}

/// Validates that every cell uses the numerology of the first cell, as a single Open Fronthaul timing manager drives
/// all cells. Returns true on success, otherwise false.
static bool check_cells_numerology(const std::vector<ofh::sector_configuration>& sectors)
{
  for (unsigned i = 1, e = sectors.size(); i != e; ++i) {
    if (sectors[i].cp != sectors.front().cp || sectors[i].scs != sectors.front().scs) {
      fmt::println("Cells '{}' and '{}' configure a different cyclic prefix or subcarrier spacing, but a single Open "
                   "Fronthaul timing manager only supports a common numerology",
                   sectors.front().sector_id,
                   sectors[i].sector_id);

      return false;
    }
  }

  return true;
}

/// Fronthaul stream of a shared network interface, claimed by one cell.
struct eaxc_stream_owner {
  /// Radio Unit MAC address of the stream, the destination MAC address of the claiming cell.
  ether::mac_address mac_dst_address;
  /// eAxC identifier of the stream.
  ofh::eaxc_id_t eaxc;
  /// Identifier of the cell claiming the stream.
  unsigned sector_id;

  /// Returns true when both owners claim the same stream, that is the same Radio Unit MAC address and eAxC
  /// identifier.
  bool claims_same_stream(const eaxc_stream_owner& other) const
  {
    return mac_dst_address == other.mac_dst_address && eaxc == other.eaxc;
  }
};

/// Returns the textual representation of the given MAC address.
static std::string format_mac_address(const ether::mac_address& mac)
{
  return fmt::format("{:02x}:{:02x}:{:02x}:{:02x}:{:02x}:{:02x}", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

/// Validates the cells that share a network interface. Returns true on success, otherwise false.
static bool check_cells_sharing_interface(const std::vector<ofh::sector_configuration>& sectors)
{
  for (unsigned i = 0, e = sectors.size(); i != e; ++i) {
    // Validate every interface once, starting from its first cell.
    bool is_first_cell_with_interface = true;
    for (unsigned j = 0; j != i; ++j) {
      is_first_cell_with_interface = is_first_cell_with_interface && sectors[j].interface != sectors[i].interface;
    }
    if (!is_first_cell_with_interface) {
      continue;
    }

    // Collect the cells sharing the interface of the current cell.
    std::vector<unsigned> group{i};
    for (unsigned j = i + 1; j != e; ++j) {
      if (sectors[j].interface == sectors[i].interface) {
        group.push_back(j);
      }
    }

    if (group.size() == 1) {
      continue;
    }

    if (group.size() > ofh::MAX_NOF_CELLS_SHARING_INTERFACE) {
      fmt::println("'{}' cells share the network interface '{}', but at most '{}' cells are supported",
                   group.size(),
                   sectors[i].interface,
                   ofh::MAX_NOF_CELLS_SHARING_INTERFACE);

      return false;
    }

    for (unsigned j : group) {
      const ofh::sector_configuration& sector = sectors[j];

      if (!sector.uses_dpdk) {
        fmt::println("Cells '{}' and '{}' share the network interface '{}', but sharing a network interface requires "
                     "DPDK",
                     sectors[i].sector_id,
                     sector.sector_id,
                     sector.interface);

        return false;
      }

      if (sector.mtu_size != sectors[i].mtu_size ||
          sector.is_promiscuous_mode_enabled != sectors[i].is_promiscuous_mode_enabled ||
          sector.is_link_status_check_enabled != sectors[i].is_link_status_check_enabled) {
        fmt::println("Cells '{}' and '{}' share the network interface '{}', but configure a different MTU size, "
                     "promiscuous mode or link status checking",
                     sectors[i].sector_id,
                     sector.sector_id,
                     sector.interface);

        return false;
      }
    }

    // The eAxC identifiers claimed with one Radio Unit MAC address must be unique within the reception and the
    // transmission namespaces of the shared interface, as the fronthaul traffic of the shared port is
    // demultiplexed by Radio Unit MAC address, direction and eAxC identifier. Cells of different Radio Units may
    // reuse the identifiers.
    std::vector<eaxc_stream_owner> rx_eaxc_owners;
    std::vector<eaxc_stream_owner> dl_eaxc_owners;
    for (unsigned j : group) {
      const ofh::sector_configuration& sector = sectors[j];

      auto check_eaxc = [](std::vector<eaxc_stream_owner>&  eaxc_owners,
                           const ofh::sector_configuration& owner_sector,
                           ofh::eaxc_id_t                   eaxc) {
        const eaxc_stream_owner owner{owner_sector.mac_dst_address, eaxc, owner_sector.sector_id};
        auto existing = std::find_if(eaxc_owners.begin(), eaxc_owners.end(), [&owner](const auto& other) {
          return other.claims_same_stream(owner);
        });
        if (existing != eaxc_owners.end()) {
          // The same cell may claim one eAxC in both the uplink and the PRACH reception lists: an endpoint supporting
          // mixed numerology can carry PUSCH and PRACH on one eAxC, see O-RAN.WG4.CUS, clause 5.1.3.2.7.
          if (existing->sector_id == owner_sector.sector_id) {
            return true;
          }

          fmt::println("The eAxC id '{}' is configured in cells '{}' and '{}' with the Radio Unit MAC address '{}' on "
                       "the network interface '{}', but cells sharing a network interface and a Radio Unit MAC address "
                       "must configure unique eAxC identifiers",
                       eaxc,
                       existing->sector_id,
                       owner_sector.sector_id,
                       format_mac_address(owner.mac_dst_address),
                       owner_sector.interface);

          return false;
        }

        eaxc_owners.push_back(owner);

        return true;
      };

      for (auto eaxc : sector.prach_eaxc) {
        if (!check_eaxc(rx_eaxc_owners, sector, eaxc)) {
          return false;
        }
      }
      for (auto eaxc : sector.ul_eaxc) {
        if (!check_eaxc(rx_eaxc_owners, sector, eaxc)) {
          return false;
        }
      }
      for (auto eaxc : sector.dl_eaxc) {
        if (!check_eaxc(dl_eaxc_owners, sector, eaxc)) {
          return false;
        }
      }
    }
  }

  return true;
}

bool ocudu::is_valid_ru_ofh_config(const ru_ofh_configuration& config)
{
  for (const auto& sector : config.sector_configs) {
    if (auto result = ofh::validate_compression_params(sector.ul_compression_params); !result.has_value()) {
      fmt::println("Uplink {}", result.error());

      return false;
    }

    if (auto result = ofh::validate_compression_params(sector.dl_compression_params); !result.has_value()) {
      fmt::println("Downlink {}", result.error());

      return false;
    }

    if (auto result = ofh::validate_compression_params(sector.prach_compression_params); !result.has_value()) {
      fmt::println("PRACH {}", result.error());

      return false;
    }

    if (sector.dl_beamforming.has_value()) {
      if (auto result = ofh::validate_compression_params(sector.dl_beamforming->bfw_compr_params);
          !result.has_value()) {
        fmt::println("Beamforming weights {}", result.error());

        return false;
      }
    }

    if (!check_eaxcs_id(sector)) {
      return false;
    }
  }

  if (!check_cells_numerology(config.sector_configs) || !check_cells_sharing_interface(config.sector_configs)) {
    return false;
  }

  return true;
}
