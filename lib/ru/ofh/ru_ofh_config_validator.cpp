// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "ocudu/adt/format.h"
#include "ocudu/ofh/compression/compression_validator.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ofh/ofh_eaxc_formatters.h"
#include "ocudu/ru/ofh/ru_ofh_configuration.h"
#include <algorithm>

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

  return true;
}
