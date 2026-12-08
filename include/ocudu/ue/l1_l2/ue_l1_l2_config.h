// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/static_vector.h"
#include "ocudu/adt/strong_type.h"
#include "ocudu/ran/arfcn.h"
#include "ocudu/ran/dmrs/dmrs.h"
#include "ocudu/ran/pci.h"
#include "ocudu/ran/pdcch/coreset.h"
#include "ocudu/ran/pdcch/search_space.h"
#include "ocudu/ran/physical_cell_group.h"
#include "ocudu/ran/prach/prach_subcarrier_spacing.h"
#include "ocudu/ran/pucch/pucch_configuration.h"
#include "ocudu/ran/rnti.h"
#include "ocudu/ran/sr_configuration.h"
#include "ocudu/ran/subcarrier_spacing.h"
#include "ocudu/ran/tdd/tdd_ul_dl_config.h"
#include "ocudu/scheduler/config/bwp_configuration.h"
#include "ocudu/scheduler/config/serving_cell_config.h"
#include <cstdint>
#include <optional>
#include <vector>

namespace ocudu::oue {

/// UE-local cell handle.
using ue_cell_id_t = uint8_t;

/// [Implementation-defined] Handle for the selected cell in single-cell operation.
inline constexpr ue_cell_id_t UE_PCELL_ID = 0;

/// [Implementation-defined] Maximum number of cells in one search result.
inline constexpr unsigned UE_MAX_CELL_SEARCH_RESULTS = 8;

/// RNTI category for PDCCH monitoring.
enum class ue_rnti_type : uint8_t { si, p, ra, tc, c };

/// RNTI and its DCI interpretation.
struct ue_monitored_rnti {
  rnti_t       value = rnti_t::INVALID_RNTI;
  ue_rnti_type type  = ue_rnti_type::c;
};

/// [Implementation-defined] Maximum number of RNTIs monitored per cell.
inline constexpr unsigned UE_MAX_MONITORED_RNTIS = 8;

/// Fixed-capacity storage for a cell's monitored RNTIs.
using ue_monitored_rnti_list = static_vector<ue_monitored_rnti, UE_MAX_MONITORED_RNTIS>;

/// Slot count in the serving-cell numerology.
using ue_slot_count = strong_type<unsigned, struct ue_slot_count_tag, strong_equality>;

/// Stable timing limits for the configured serving-cell numerology.
struct ue_l1_timing_info {
  /// Minimum number of slots between a TX request and its air-interface TX slot.
  ue_slot_count min_tx_lead_slots{0};
  /// Maximum RT delivery delay in slots for PDSCH results and UL grants, measured from their reception slots.
  ue_slot_count max_dl_result_delay_slots{0};
};

/// SSB search parameters before cell selection.
struct ue_cell_search_request {
  arfcn_t              ssb_arfcn = 0;
  subcarrier_spacing   ssb_scs   = subcarrier_spacing::invalid;
  std::optional<pci_t> target_pci;
};

/// Detected cell and its SSB signal strength.
struct ue_cell_search_candidate {
  /// Default placeholder before cell selection.
  ue_cell_id_t       cell_id     = UE_PCELL_ID;
  pci_t              pci         = INVALID_PCI;
  arfcn_t            ssb_arfcn   = 0;
  subcarrier_spacing ssb_scs     = subcarrier_spacing::invalid;
  float              ss_rsrp_dbm = 0;
};

/// Outcome of one cell search.
enum class ue_cell_search_status : uint8_t { found, not_found, timeout, aborted };

/// Completed cell search. Only a found result carries candidates.
struct ue_cell_search_result {
  ue_cell_search_status                                               status = ue_cell_search_status::not_found;
  static_vector<ue_cell_search_candidate, UE_MAX_CELL_SEARCH_RESULTS> cells;
};

/// Common cell snapshot from MIB and SIB1, as per TS 38.331, Sections 6.2.2 and 6.3.2.
struct ue_cell_common_config {
  ue_cell_id_t                       cell_id         = UE_PCELL_ID;
  pci_t                              pci             = INVALID_PCI;
  subcarrier_spacing                 scs_common      = subcarrier_spacing::invalid;
  dmrs_typeA_position                dmrs_type_a_pos = dmrs_typeA_position::pos2;
  std::optional<coreset0_index>      coreset0;
  std::optional<search_space0_index> search_space0;

  /// SIB1 parameters. The carrier/BWP snapshots are absent during MIB-only acquisition.
  std::optional<dl_config_common>        downlink;
  std::optional<ul_config_common>        uplink;
  std::optional<tdd_ul_dl_config_common> tdd;
  /// PRACH SCS for the RACH common configuration of the initial UL BWP.
  prach_subcarrier_spacing msg1_scs = prach_subcarrier_spacing::invalid;
};

/// Ordered PUCCH resources and payload limit for a dedicated resource set.
struct ue_pucch_resource_set {
  pucch_res_set_id                                                              id = pucch_res_set_id::set_0;
  static_vector<pucch_res_id_t, MAX_NOF_PUCCH_RESOURCES_PER_PUCCH_RESOURCE_SET> resources;
  std::optional<unsigned>                                                       max_payload_bits;
};

/// Dedicated cell snapshot from RRCReconfiguration, as per TS 38.331, Sections 5.3.5 and 6.3.2.
struct ue_cell_dedicated_config {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  /// C-RNTI this snapshot applies to. PDCCH monitoring follows the monitored set only.
  rnti_t                      c_rnti = rnti_t::INVALID_RNTI;
  bwp_downlink_dedicated      downlink;
  std::optional<pusch_config> pusch;
  /// Dedicated PUCCH resources, indexed by their local dedicated IDs.
  std::vector<pucch_resource>        pucch_resources;
  std::vector<ue_pucch_resource_set> pucch_resource_sets;
  /// HARQ-ACK codebook, as per TS 38.331, Section 6.3.2.
  std::optional<pdsch_harq_ack_codebook> harq_ack_codebook;
  /// Feedback offsets in UL slots, as per TS 38.331, Section 6.3.2.
  static_vector<ue_slot_count, 8>                                         dl_data_to_ul_ack;
  static_vector<scheduling_request_resource_config, MAX_NOF_SR_RESOURCES> sr_resources;
  /// Format-wide PUCCH configuration, as per TS 38.331, Section 6.3.2.
  std::optional<pucch_common_all_formats> pucch_format_1;
  std::optional<pucch_common_all_formats> pucch_format_2;
  std::optional<pucch_common_all_formats> pucch_format_3;
  std::optional<pucch_common_all_formats> pucch_format_4;
};

} // namespace ocudu::oue
