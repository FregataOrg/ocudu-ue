// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../rrc_ue_context.h"
#include "../rrc_ue_logger.h"
#include "rrc_ue_event_manager.h"
#include "ocudu/asn1/rrc_nr/dl_dcch_msg_ies.h"
#include "ocudu/asn1/rrc_nr/rrc_nr.h"
#include "ocudu/asn1/rrc_nr/ue_cap.h"
#include "ocudu/ran/band_helper.h"
#include "ocudu/rrc/rrc_ue.h"
#include "ocudu/support/async/async_task.h"
#include "ocudu/support/async/eager_async_task.h"
#include <chrono>

namespace ocudu::ocucp {

/// \brief Handles the setup of UE capabilities in the RRC UE.
class rrc_ue_capability_transfer_procedure
{
public:
  rrc_ue_capability_transfer_procedure(rrc_ue_context_t&                           context_,
                                       rrc_ue_security_mode_command_proc_notifier& rrc_ue_notifier_,
                                       rrc_ue_event_manager&                       event_mng_,
                                       rrc_ue_logger&                              logger_);

  void operator()(coro_context<async_task<bool>>& ctx);

  static const char* name() { return "RRC UE Capability Transfer Procedure"; }

private:
  /// \remark Send RRC UE Capability Enquiry, see section 5.6.1.1 in TS 38.331
  void send_rrc_ue_capability_enquiry();

  rrc_ue_context_t& context;

  rrc_ue_security_mode_command_proc_notifier& rrc_ue;    // handler to the parent RRC UE object
  rrc_ue_event_manager&                       event_mng; // event manager for the RRC UE entity
  rrc_ue_logger&                              logger;

  std::chrono::milliseconds     procedure_timeout{0};
  rrc_transaction               transaction;
  eager_async_task<rrc_outcome> task;

  bool procedure_result = false;
};

/// E-UTRA operating bands, as per TS 36.101 Table 5.5-1.
static const std::array<uint16_t, 68> all_eutra_bands{
    1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 17, 18, 19, 20, 21, 22, 23,  24, 25,
    26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46,  47, 48,
    49, 50, 51, 52, 53, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 85, 87, 88, 103, 106};

/// \brief Builds a freqBandListFilter covering every NR (FR1 and FR2) and E-UTRA operating band.
///
/// TS 38.331 clause 5.6.1.4 has the UE compile its band combinations from the bands listed in frequencyBandListFilter,
/// so listing every band is how the network asks for the UE's full, unrestricted capabilities. Omitting the filter does
/// not achieve that: the clause states that "capability enquiry without frequencyBandListFilter is not supported", and
/// a UE with no filter to iterate reports no band combinations and no feature sets at all.
inline asn1::rrc_nr::freq_band_list_l make_all_bands_freq_band_list_filter()
{
  asn1::rrc_nr::freq_band_list_l band_list_filter;

  auto add_nr_band = [&band_list_filter](nr_band band) {
    asn1::rrc_nr::freq_band_info_c band_info;
    band_info.set_band_info_nr().band_nr = nr_band_to_uint(band);
    band_list_filter.push_back(band_info);
  };
  for (nr_band band : all_nr_bands_fr1) {
    add_nr_band(band);
  }
  for (nr_band band : all_nr_bands_fr2) {
    add_nr_band(band);
  }

  // E-UTRA bands are listed alongside the NR ones so that the UE also reports the feature sets and band combinations
  // used for (NG)EN-DC and NE-DC.
  for (uint16_t band : all_eutra_bands) {
    asn1::rrc_nr::freq_band_info_c band_info;
    band_info.set_band_info_eutra().band_eutra = band;
    band_list_filter.push_back(band_info);
  }

  return band_list_filter;
}

/// \brief Fills ASN.1 RRC UE Capability Enquiry struct.
/// \param[out] rrc_ue_cap_enquiry The RRC UE Capability Enquiry ASN.1 struct to fill.
/// \param[in] rrc_transaction_id The RRC transaction id.
/// \note Requests every RAT type (NR, EN-DC/NR-DC, LTE), each filtered on every known band, so the UE reports its full
/// capabilities rather than only what applies to the serving cell.
inline void fill_asn1_rrc_ue_capability_enquiry(asn1::rrc_nr::ue_cap_enquiry_s& rrc_ue_cap_enquiry,
                                                uint8_t                         rrc_transaction_id)
{
  using namespace asn1::rrc_nr;
  ue_cap_enquiry_ies_s& ue_cap_ies      = rrc_ue_cap_enquiry.crit_exts.set_ue_cap_enquiry();
  rrc_ue_cap_enquiry.rrc_transaction_id = rrc_transaction_id;

  // Pack the UE-CapabilityRequestFilterNR once and reuse it for the RAT types that carry it.
  ue_cap_request_filt_nr_s cap_request_filt_nr;
  cap_request_filt_nr.freq_band_list_filt = make_all_bands_freq_band_list_filter();
  byte_buffer   cap_request_filt_nr_packed;
  asn1::bit_ref bref{cap_request_filt_nr_packed};
  if (cap_request_filt_nr.pack(bref) != asn1::OCUDUASN_SUCCESS) {
    cap_request_filt_nr_packed.clear();
  }

  for (rat_type_opts::options rat : {rat_type_opts::nr, rat_type_opts::eutra_nr, rat_type_opts::eutra}) {
    asn1::rrc_nr::ue_cap_rat_request_s ue_cap_rat_request;
    ue_cap_rat_request.rat_type = rat;
    if (rat != rat_type_opts::eutra) {
      // For rat-Type nr and eutra-nr, capabilityRequestFilter carries a UE-CapabilityRequestFilterNR.
      ue_cap_rat_request.cap_request_filt = cap_request_filt_nr_packed.copy();
    }
    // For rat-Type eutra the filter would be a UE-CapabilityRequestFilterEUTRA-NR from TS 36.331, which is not among
    // the ASN.1 types generated here, so it is left absent. The UE-EUTRA-Capability container already carries the full
    // E-UTRA band list and band combinations, which predate the filter mechanism.
    ue_cap_ies.ue_cap_rat_request_list.push_back(ue_cap_rat_request);
  }
}

} // namespace ocudu::ocucp
