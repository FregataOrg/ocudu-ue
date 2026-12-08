// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ue_l1_l2_config.h"
#include "ocudu/adt/bounded_integer.h"
#include "ocudu/adt/byte_buffer.h"
#include "ocudu/adt/span.h"
#include "ocudu/adt/static_vector.h"
#include "ocudu/ran/harq_id.h"
#include "ocudu/ran/resource_allocation/ofdm_symbol_range.h"
#include "ocudu/ran/resource_allocation/rb_bitmap.h"
#include "ocudu/ran/resource_allocation/rb_interval.h"
#include "ocudu/ran/sch/sch_mapping_type.h"
#include "ocudu/ran/sch/sch_mcs.h"
#include "ocudu/ran/slot_point.h"
#include "ocudu/ran/ssb/ssb_configuration.h"
#include "ocudu/ran/time_alignment_config.h"
#include "ocudu/support/rtsan.h"
#include "ocudu/support/units.h"
#include <cstdint>
#include <optional>
#include <variant>

namespace ocudu::oue {

/// [Implementation-defined] Maximum number of per-TB HARQ-ACK decisions in one UCI request.
inline constexpr unsigned UE_MAX_HARQ_ACK_BITS = MAX_NOF_HARQS_NON_NTN;

/// Uplink carrier identifier in the RA-RNTI calculation, as per TS 38.321, Section 5.1.3.
enum class ue_ul_carrier_id : uint8_t { normal, supplementary };

/// PRACH transmission and selected occasion.
struct ue_prach_tx_request {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  /// First slot of the occasion in the native UL slot numerology.
  /// Both sides apply ra_helper::get_prach_occasion_slot_index and ra_helper::get_ra_rnti for the reference numerology.
  slot_point       tx_slot;
  uint8_t          start_symbol  = 0;
  uint8_t          fdm_index     = 0;
  ue_ul_carrier_id ul_carrier_id = ue_ul_carrier_id::normal;
  uint8_t          preamble_id   = 0;
  /// Target received preamble power, as per TS 38.321, Section 5.1.3.
  float preamble_received_target_power_dbm = 0;
};

/// Resolved PUSCH allocation within the active UL BWP (initial UL BWP for RAR in v1).
struct ue_pusch_allocation {
  /// Contiguous type-1 or bitmap type-0 allocation, expressed in BWP-relative VRBs.
  std::variant<vrb_interval, vrb_bitmap> vrbs;
  ofdm_symbol_range                      symbols;
  sch_mapping_type                       mapping = sch_mapping_type::typeA;
  sch_mcs_index                          mcs{0};
  bool                                   frequency_hopping = false;
  /// BWP-relative first VRB of the second hop, when resolved.
  std::optional<uint16_t> second_hop_start_vrb;
};

/// DCI-scheduled PUSCH grant, including TC-RNTI retransmissions of Msg3.
struct ue_ul_grant_info {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  /// Air slot of the scheduling PDCCH.
  slot_point rx_slot;
  /// Absolute PUSCH slot after applying k2.
  slot_point tx_slot;
  rnti_t     rnti    = rnti_t::INVALID_RNTI;
  harq_id_t  harq_id = INVALID_HARQ_ID;
  /// Raw toggling new data indicator.
  bool                ndi = false;
  uint8_t             rv  = 0;
  units::bytes        tbs{0};
  ue_pusch_allocation allocation;
};

/// RAR-granted Msg3 parameters, as per TS 38.213, Sections 8.2 and 8.3.
struct ue_msg3_parameters {
  /// Encoded three-bit TPC command from the RAR grant.
  bounded_integer<uint8_t, 0, 7> tpc{0};
  /// Reserved CSI request bit from the RAR grant.
  bool csi_request = false;
};

/// Scheduled PUSCH transmission.
struct ue_pusch_tx_request {
  ue_cell_id_t        cell_id = UE_PCELL_ID;
  slot_point          tx_slot;
  rnti_t              rnti    = rnti_t::INVALID_RNTI;
  harq_id_t           harq_id = INVALID_HARQ_ID;
  uint8_t             rv      = 0;
  ue_pusch_allocation allocation;
  /// Parameters present for the initial RAR-granted Msg3 transmission.
  std::optional<ue_msg3_parameters> msg3;
  /// View into the MAC-owned HARQ buffer. The bytes remain valid and unchanged through the TX slot.
  span<const uint8_t> transport_block;

  /// Returns whether the transmission is the RAR-granted Msg3.
  bool is_msg3() const { return msg3.has_value(); }
};

/// DL HARQ metadata for one scheduled transport block.
struct ue_dl_harq_info {
  harq_id_t harq_id = INVALID_HARQ_ID;
  /// Raw toggling new data indicator.
  bool         ndi = false;
  uint8_t      rv  = 0;
  units::bytes tbs{0};
  /// Absolute UL feedback slot after applying k1.
  slot_point harq_feedback_slot;
  /// Raw PUCCH resource indicator, if available.
  std::optional<bounded_integer<uint8_t, 0, 7>> pucch_resource_indicator;
};

/// PDSCH decode result for one transport block.
struct ue_dl_pdsch_indication {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  slot_point   rx_slot;
  rnti_t       rnti   = rnti_t::INVALID_RNTI;
  bool         crc_ok = false;
  /// HARQ metadata, absent for SIB1, RAR and paging.
  std::optional<ue_dl_harq_info> harq;
  /// Owned, preallocated DL transport block. Empty if CRC fails.
  byte_buffer transport_block;
};

/// One ACK/NACK bit with its DL transport block identity.
struct ue_harq_ack_bit {
  slot_point rx_slot;
  harq_id_t  harq_id = INVALID_HARQ_ID;
  bool       ack     = false;
};

/// Positive SR for a configured SchedulingRequestResourceConfig.
struct ue_sr_request {
  ue_sr_resource_config::resource_id sr_resource_id{1};
};

/// UCI for an absolute feedback slot, potentially multiplexed onto PUSCH by L1.
struct ue_pucch_tx_request {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  slot_point   tx_slot;
  rnti_t       rnti = rnti_t::INVALID_RNTI;
  /// Per-TB bits in any order. Omit suppressed feedback.
  static_vector<ue_harq_ack_bit, UE_MAX_HARQ_ACK_BITS> harq_ack;
  std::optional<ue_sr_request>                         sr;
};

/// Absolute timing advance from RAR, as per TS 38.213, Section 4.2.
struct ue_absolute_timing_advance {
  ue_cell_id_t                       cell_id = UE_PCELL_ID;
  time_alignment_group::id_t         tag_id{0};
  slot_point                         rx_slot;
  bounded_integer<uint16_t, 0, 4095> command{0};
};

/// Relative timing advance from a MAC CE, as per TS 38.213, Section 4.2.
struct ue_relative_timing_advance {
  ue_cell_id_t                    cell_id = UE_PCELL_ID;
  time_alignment_group::id_t      tag_id{0};
  slot_point                      rx_slot;
  bounded_integer<uint8_t, 0, 63> command{0};
};

/// Decoded MIB and associated PBCH timing.
struct ue_mib_indication {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  slot_point   rx_slot;
  pci_t        pci = INVALID_PCI;
  /// Packed BCCH-BCH payload in the low 24 bits.
  uint32_t                           mib_payload_24bit = 0;
  ssb_id_t                           ssb_index{0};
  bool                               half_frame_bit = false;
  bounded_integer<uint16_t, 0, 1023> sfn{0};
  /// Decoded k_SSB, including values without an associated Type0-PDCCH CORESET, as per TS 38.213, Section 4.1.
  bounded_integer<uint8_t, 0, 31> k_ssb{0};
  float                           ss_rsrp_dbm = 0;
  float                           cfo_hz      = 0;
};

/// SSB measurements for radio resource management.
struct ue_rrm_measurement_indication {
  ue_cell_id_t cell_id = UE_PCELL_ID;
  slot_point   rx_slot;
  pci_t        pci = INVALID_PCI;
  ssb_id_t     ssb_index{0};
  float        ss_rsrp_dbm = 0;
  float        ss_rsrq_db  = 0;
  float        ss_sinr_db  = 0;
};

/// Radio link monitoring status for an indication period.
enum class ue_sync_status : uint8_t { in_sync, out_of_sync };

/// \brief Gateway from UE MAC and RRC to L1.
///
/// Reserved extensions cover BWP switching in cell configuration, paging occasions and DRX in monitoring,
/// search cancellation, neighbour measurement configuration, and PHR, P_CMAX, TPC and TAG-scoped UL stopping in
/// uplink control.
class ue_l1_gateway
{
public:
  virtual ~ue_l1_gateway() = default;

  /// Starts cell search on ctrl. Completion uses on_cell_search_result.
  virtual void start_cell_search(const ue_cell_search_request& request) = 0;
  /// Applies the common cell snapshot on ctrl. L1 publishes prepared configuration at a slot boundary.
  virtual void configure_cell_common(const ue_cell_common_config& config) = 0;
  /// Applies the dedicated cell snapshot on ctrl. L1 publishes prepared configuration at a slot boundary.
  virtual void configure_cell_dedicated(const ue_cell_dedicated_config& config) = 0;
  /// Returns the timing limits for the configured serving-cell numerology on ctrl.
  virtual ue_l1_timing_info get_timing_info(ue_cell_id_t cell_id = UE_PCELL_ID) const = 0;
  /// Resets the full L1 on ctrl.
  virtual void reset_l1() = 0;

  /// Replaces the cell's monitored RNTIs on rt for all PDCCH occasions from first_slot onward. L1 monitors PDCCH only
  /// for RNTIs in this set. A call replaces a set that has not yet taken effect, and a first_slot that is not in the
  /// future applies from the next slot L1 processes. L1 copies the set into fixed-capacity storage before returning.
  /// An empty set disables monitoring.
  virtual void set_monitored_rntis(ue_cell_id_t                  cell_id,
                                   slot_point                    first_slot,
                                   const ue_monitored_rnti_list& rntis) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Schedules PRACH on rt, subject to the TX lead time.
  virtual void send_prach_tx(const ue_prach_tx_request& request) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Schedules PUSCH on rt. L1 finishes reading the borrowed TB by the end of its TX slot.
  virtual void send_pusch_tx(const ue_pusch_tx_request& request) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Submits UCI decisions on rt. L1 orders the codebook, selects PUCCH resources and resolves overlap with PUSCH.
  virtual void send_pucch_tx(const ue_pucch_tx_request& request) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Applies an absolute timing advance on rt using the reception slot and TAG.
  virtual void set_timing_advance(const ue_absolute_timing_advance& command) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Applies a relative timing advance on rt using the reception slot and TAG.
  virtual void set_timing_advance(const ue_relative_timing_advance& command) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Flushes the cell's DL soft buffers on rt for MAC reset, alignment expiry or contention failure.
  virtual void flush_dl_harq(ue_cell_id_t cell_id) OCUDU_RTSAN_NONBLOCKING = 0;
};

/// \brief Notifier from L1 to UE MAC and RRC.
///
/// L1 marshals RT calls onto rt and sends slot n before any RT indication with reception slot n. It delivers all DL
/// results and UL grants for reception slot n before the slot indication for n + max_dl_result_delay_slots + 1.
class ue_l1_notifier
{
public:
  virtual ~ue_l1_notifier() = default;

  /// Reports every slot of the local L1 clock on rt from stack clock startup, including before synchronisation,
  /// during cell search, radio-link-failure recovery and handover. Slot numbering is local to L1 before
  /// synchronisation and discontinuous on re-timing at first synchronisation, serving cell or numerology changes.
  virtual void on_slot_indication(slot_point slot) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Reports a DCI-scheduled PUSCH on rt in time for the TX lead requirement.
  virtual void on_ul_grant(const ue_ul_grant_info& grant) OCUDU_RTSAN_NONBLOCKING = 0;
  /// Transfers a PDSCH result on rt. L1 uses NDI/TBS for soft combining. MAC decides delivery, duplicates and ACK.
  virtual void on_dl_pdsch(ue_dl_pdsch_indication&& indication) OCUDU_RTSAN_NONBLOCKING = 0;

  /// Reports a completed cell search on ctrl.
  virtual void on_cell_search_result(const ue_cell_search_result& result) = 0;
  /// Reports the MIB and its reception time on ctrl.
  virtual void on_mib_indication(const ue_mib_indication& indication) = 0;
  /// Reports a radio link monitoring result to RRC on ctrl.
  virtual void on_sync_status(ue_cell_id_t cell_id, slot_point rx_slot, ue_sync_status status) = 0;
  /// Reports RRM measurements on ctrl.
  virtual void on_rrm_measurement(const ue_rrm_measurement_indication& indication) = 0;
};

} // namespace ocudu::oue
