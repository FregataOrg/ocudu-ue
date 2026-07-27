// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../rrc_ue_context.h"
#include "../rrc_ue_logger.h"
#include "rrc_ue_event_manager.h"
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

/// \brief Fills ASN.1 RRC UE Capability Enquiry struct.
/// \param[out] rrc_ue_cap_enquiry The RRC UE Capability Enquiry ASN.1 struct to fill.
/// \param[in] rrc_transaction_id The RRC transaction id.
/// \note Spike/research mode: requests every RAT type (NR, EN-DC/NR-DC, LTE) with no band filter, so the UE reports
/// its full, unrestricted capabilities rather than only what applies to the serving cell.
inline void fill_asn1_rrc_ue_capability_enquiry(asn1::rrc_nr::ue_cap_enquiry_s& rrc_ue_cap_enquiry,
                                                uint8_t                         rrc_transaction_id)
{
  using namespace asn1::rrc_nr;
  ue_cap_enquiry_ies_s& ue_cap_ies      = rrc_ue_cap_enquiry.crit_exts.set_ue_cap_enquiry();
  rrc_ue_cap_enquiry.rrc_transaction_id = rrc_transaction_id;

  for (rat_type_opts::options rat : {rat_type_opts::nr, rat_type_opts::eutra_nr, rat_type_opts::eutra}) {
    asn1::rrc_nr::ue_cap_rat_request_s ue_cap_rat_request;
    ue_cap_rat_request.rat_type = rat;
    // Leave cap_request_filt empty (no filter) so the UE reports unrestricted capabilities for this RAT type,
    // across every band it supports.
    ue_cap_ies.ue_cap_rat_request_list.push_back(ue_cap_rat_request);
  }
}

} // namespace ocudu::ocucp
