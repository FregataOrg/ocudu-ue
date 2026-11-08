// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/ofh/compression/compression_params.h"
#include "ocudu/ofh/ofh_constants.h"
#include "ocudu/ran/cyclic_prefix.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include <gtest/gtest.h>
#include <string>

using namespace ocudu;
using namespace ocudu::ofh;

namespace {

/// Builds a valid sector configuration for the given cell, with eAxC identifiers derived from the cell index.
ofh::sector_configuration make_valid_sector(unsigned sector_id, const std::string& interface)
{
  ofh::sector_configuration sector{};
  sector.sector_id                    = sector_id;
  sector.interface                    = interface;
  sector.is_promiscuous_mode_enabled  = false;
  sector.is_link_status_check_enabled = false;
  sector.mtu_size                     = units::bytes{9000};
  sector.cp                           = cyclic_prefix::NORMAL;
  sector.scs                          = subcarrier_spacing::kHz30;
  sector.uses_dpdk                    = true;
  sector.ul_compression_params        = {compression_type::BFP, 9};
  sector.dl_compression_params        = {compression_type::BFP, 9};
  sector.prach_compression_params     = {compression_type::BFP, 9};

  unsigned eaxc_base       = sector_id * 4U;
  sector.prach_eaxc        = {ofh::eaxc_id_t{eaxc_base + 3U}};
  sector.dl_eaxc           = {ofh::eaxc_id_t{eaxc_base}, ofh::eaxc_id_t{eaxc_base + 1U}};
  sector.ul_eaxc           = {ofh::eaxc_id_t{eaxc_base}, ofh::eaxc_id_t{eaxc_base + 1U}};

  return sector;
}

/// Builds a valid single cell configuration.
ru_ofh_configuration make_valid_config()
{
  ru_ofh_configuration config;
  config.gps_Alpha = 0;
  config.gps_Beta  = 0;
  config.sector_configs.push_back(make_valid_sector(0, "0000:01:00.1"));

  return config;
}

} // namespace

TEST(ru_ofh_config_validator, single_cell_configuration_is_valid)
{
  ASSERT_TRUE(is_valid_ru_ofh_config(make_valid_config()));
}

TEST(ru_ofh_config_validator, cells_sharing_an_interface_with_unique_eaxcs_are_valid)
{
  ru_ofh_configuration config = make_valid_config();
  config.sector_configs.push_back(make_valid_sector(1, "0000:01:00.1"));

  ASSERT_TRUE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, duplicate_eaxc_in_cells_sharing_an_interface_is_invalid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.dl_eaxc.front()           = ofh::eaxc_id_t{0};
  config.sector_configs.push_back(sector);

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, cells_of_different_radio_units_reusing_eaxcs_are_valid)
{
  // Two O-RUs behind one DU port may reuse the same eAxC identifiers, as their fronthaul traffic is separated by the
  // Radio Unit MAC address.
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.mac_dst_address           = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
  sector.dl_eaxc                   = {ofh::eaxc_id_t{0}, ofh::eaxc_id_t{1}};
  sector.ul_eaxc                   = {ofh::eaxc_id_t{0}, ofh::eaxc_id_t{1}};
  sector.prach_eaxc                = {ofh::eaxc_id_t{3}};
  config.sector_configs.push_back(sector);

  ASSERT_TRUE(is_valid_ru_ofh_config(config));
}
TEST(ru_ofh_config_validator, duplicate_eaxc_between_prach_and_uplink_of_cells_sharing_an_interface_is_invalid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.prach_eaxc                = {ofh::eaxc_id_t{1}};
  config.sector_configs.push_back(sector);

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}
TEST(ru_ofh_config_validator, duplicate_eaxc_in_cells_using_different_interfaces_is_valid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.2");
  sector.dl_eaxc                   = {ofh::eaxc_id_t{0}, ofh::eaxc_id_t{1}};
  sector.ul_eaxc                   = {ofh::eaxc_id_t{0}, ofh::eaxc_id_t{1}};
  sector.prach_eaxc                = {ofh::eaxc_id_t{3}};
  config.sector_configs.push_back(sector);

  ASSERT_TRUE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, cells_with_different_numerology_are_invalid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.2");
  sector.scs                       = subcarrier_spacing::kHz15;
  config.sector_configs.push_back(sector);

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, sharing_an_interface_without_dpdk_is_invalid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.uses_dpdk                 = false;
  config.sector_configs.push_back(sector);

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, sharing_an_interface_with_different_mtu_is_invalid)
{
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.mtu_size                  = units::bytes{1500};
  config.sector_configs.push_back(sector);

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, too_many_cells_sharing_an_interface_is_invalid)
{
  ru_ofh_configuration config = make_valid_config();
  for (unsigned i = 1; i != MAX_NOF_CELLS_SHARING_INTERFACE; ++i) {
    config.sector_configs.push_back(make_valid_sector(i, "0000:01:00.1"));
  }
  config.sector_configs.push_back(make_valid_sector(MAX_NOF_CELLS_SHARING_INTERFACE, "0000:01:00.1"));

  ASSERT_FALSE(is_valid_ru_ofh_config(config));
}

TEST(ru_ofh_config_validator, eaxc_shared_by_the_uplink_and_prach_lists_of_one_cell_is_valid)
{
  // An endpoint supporting mixed numerology can carry PUSCH and PRACH on one eAxC, see O-RAN.WG4.CUS,
  // clause 5.1.3.2.7.
  ru_ofh_configuration      config = make_valid_config();
  ofh::sector_configuration sector = make_valid_sector(1, "0000:01:00.1");
  sector.ul_eaxc.push_back(sector.prach_eaxc.front());
  config.sector_configs.push_back(sector);

  ASSERT_TRUE(is_valid_ru_ofh_config(config));
}
