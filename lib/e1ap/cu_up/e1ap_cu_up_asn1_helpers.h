// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "../common/e1ap_asn1_converters.h"
#include "../common/e1ap_logger.h"

namespace ocudu::ocuup {

/// Converts a CU-UP E1 Setup Request to its ASN.1 representation.
inline asn1::e1ap::gnb_cu_up_e1_setup_request_s cu_up_e1_setup_request_to_asn1(const cu_up_e1_setup_request& request)
{
  asn1::e1ap::gnb_cu_up_e1_setup_request_s asn1_request;

  // Fill gNB CU-UP ID.
  asn1_request->gnb_cu_up_id = request.gnb_cu_up_id;

  // Fill gNB CU-UP name.
  if (request.gnb_cu_up_name.has_value()) {
    asn1_request->gnb_cu_up_name_present = true;
    asn1_request->gnb_cu_up_name.from_string(*request.gnb_cu_up_name);
  }

  // Fill CN support.
  asn1_request->cn_support.value = static_cast<asn1::e1ap::cn_support_opts::options>(request.cn_support);

  // Fill supported PLMNs.
  for (const auto& plmn_item : request.supported_plmns) {
    // Fill PLMN ID.
    asn1::fixed_octstring<3, true> asn1_plmn_id;
    asn1_plmn_id.from_number(bcd_helper::plmn_string_to_bcd(plmn_item.plmn_id));

    // Slice support list.
    asn1::e1ap::slice_support_list_l asn1_slice_support_list;
    for (const auto& slice_item : plmn_item.slice_support_list) {
      // Fill S-NSSAI.
      asn1_slice_support_list.push_back(asn1::e1ap::slice_support_item_s{
          .ie_exts_present = false, .snssai = snssai_to_e1ap_asn1(slice_item.s_nssai), .ie_exts = {}});
    }

    // Fill NR CGI support list.
    asn1::e1ap::nr_cgi_support_list_l asn1_nr_cgi_support_list;
    for (const auto& cgi_item : plmn_item.nr_cgi_support_list) {
      // Fill NR CGI.
      asn1_nr_cgi_support_list.push_back(asn1::e1ap::nr_cgi_support_item_s{
          .ie_exts_present = false, .nr_cgi = nr_cgi_to_e1ap_asn1(cgi_item.nr_cgi), .ie_exts = {}});
    }

    // Fill NG-RAN QoS support list.
    asn1::e1ap::ng_ran_qos_support_list_l asn1_ng_ran_qos_support_list;
    for (const auto& ran_item : plmn_item.ng_ran_qos_support_list) {
      const auto& non_dyn_5qi_desc = ran_item.non_dyn_5qi_desc;

      // Fill five QI, QoS prio level, averaging window and max data burst.
      asn1::e1ap::non_dyn_5qi_descriptor_s asn1_non_dyn_5qi_desc{
          .qos_prio_level_present        = non_dyn_5qi_desc.qos_prio_level.has_value(),
          .averaging_win_present         = non_dyn_5qi_desc.averaging_win.has_value(),
          .max_data_burst_volume_present = non_dyn_5qi_desc.max_data_burst_volume.has_value(),
          .ie_exts_present               = false,
          .five_qi                       = static_cast<uint16_t>(to_underlying(non_dyn_5qi_desc.five_qi)),
          .qos_prio_level                = static_cast<uint16_t>(non_dyn_5qi_desc.qos_prio_level.value_or(0).value()),
          .averaging_win                 = static_cast<uint16_t>(non_dyn_5qi_desc.averaging_win.value_or(0)),
          .max_data_burst_volume         = static_cast<uint16_t>(non_dyn_5qi_desc.max_data_burst_volume.value_or(0)),
          .ie_exts                       = {}};

      asn1_ng_ran_qos_support_list.push_back(asn1::e1ap::ng_ran_qos_support_item_s{
          .ie_exts_present = false, .non_dyn_5qi_descriptor = asn1_non_dyn_5qi_desc, .ie_exts = {}});
    }

    asn1_request->supported_plmns.push_back(asn1::e1ap::supported_plmns_item_s{
        .qos_params_support_list_present = !plmn_item.ng_ran_qos_support_list.empty(),
        .ie_exts_present                 = false,
        .plmn_id                         = asn1_plmn_id,
        .slice_support_list              = std::move(asn1_slice_support_list),
        .nr_cgi_support_list             = std::move(asn1_nr_cgi_support_list),
        .qos_params_support_list         = {.ie_exts_present         = false,
                                            .eutran_qos_support_list = {},
                                            .ng_ran_qos_support_list = std::move(asn1_ng_ran_qos_support_list),
                                            .ie_exts                 = {}},
        .ie_exts                         = {}});
  }

  // Fill gNB CU-UP capacity.
  if (request.gnb_cu_up_capacity.has_value()) {
    asn1_request->gnb_cu_up_capacity_present = true;
    asn1_request->gnb_cu_up_capacity         = *request.gnb_cu_up_capacity;
  }

  return asn1_request;
}

/// Checks that a Bearer Context Setup Request is supported, and logs the reason when it is not.
inline bool
check_e1ap_bearer_context_setup_request_valid(const asn1::e1ap::bearer_context_setup_request_s& asn1_request,
                                              e1ap_logger&                                      logger)
{
  // We only support NG-RAN Bearer.
  if (asn1_request->sys_bearer_context_setup_request.type() !=
      asn1::e1ap::sys_bearer_context_setup_request_c::types::ng_ran_bearer_context_setup_request) {
    logger.log_error("Not handling E-UTRAN Bearers");
    return false;
  }

  // Check UE-AMBR makes sense.
  if (asn1_request->ue_dl_aggr_max_bit_rate == 0) {
    logger.log_error("Invalid UE-DL-AMBR");
    return false;
  }

  // Check activity level.
  if (asn1_request->activity_notif_level.value != asn1::e1ap::activity_notif_level_e::ue) {
    logger.log_warning("Unsupported activity notification level: {}", asn1_request->activity_notif_level.to_string());
    return false;
  }

  if (!asn1_request->ue_inactivity_timer_present) {
    logger.log_warning("Activity notification level is UE, but no UE inactivity timer present.");
    return false;
  }

  return true;
}

/// Converts an ASN.1 DRB to setup item to its E1AP representation.
inline e1ap_drb_to_setup_item_ng_ran
asn1_to_e1ap_drb_to_setup_item(const asn1::e1ap::drb_to_setup_item_ng_ran_s& asn1_drb_to_setup_item)
{
  // Fill cell group info.
  std::vector<e1ap_cell_group_info_item> cell_group_info =
      e1ap_asn1_to_cell_group_info(asn1_drb_to_setup_item.cell_group_info);

  // Fill QoS flow info to be setup.
  slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item> qos_flow_info_to_be_setup =
      e1ap_asn1_to_flow_map_info(asn1_drb_to_setup_item.qos_flow_info_to_be_setup);

  // Fill DRB data forwarding info request.
  std::optional<e1ap_data_forwarding_info_request> drb_data_forwarding_info_request;
  if (asn1_drb_to_setup_item.drb_data_forwarding_info_request_present) {
    drb_data_forwarding_info_request =
        e1ap_asn1_to_data_forwarding_info_request(asn1_drb_to_setup_item.drb_data_forwarding_info_request);
  }

  // Fill DRB inactivity timer.
  std::optional<std::chrono::seconds> drb_inactivity_timer;
  if (asn1_drb_to_setup_item.drb_inactivity_timer_present) {
    drb_inactivity_timer = std::chrono::seconds(asn1_drb_to_setup_item.drb_inactivity_timer);
  }

  // Fill PDCP SN status info.
  std::optional<e1ap_pdcp_sn_status_info> pdcp_sn_status_info;
  if (asn1_drb_to_setup_item.pdcp_sn_status_info_present) {
    pdcp_sn_status_info = e1ap_asn1_to_pdcp_sn_status_info(asn1_drb_to_setup_item.pdcp_sn_status_info);
  }

  return e1ap_drb_to_setup_item_ng_ran{.drb_id          = uint_to_drb_id(asn1_drb_to_setup_item.drb_id),
                                       .sdap_cfg        = e1ap_asn1_to_sdap_config(asn1_drb_to_setup_item.sdap_cfg),
                                       .pdcp_cfg        = e1ap_asn1_to_pdcp_config(asn1_drb_to_setup_item.pdcp_cfg),
                                       .cell_group_info = std::move(cell_group_info),
                                       .qos_flow_info_to_be_setup        = std::move(qos_flow_info_to_be_setup),
                                       .drb_data_forwarding_info_request = std::move(drb_data_forwarding_info_request),
                                       .drb_inactivity_timer             = drb_inactivity_timer,
                                       .pdcp_sn_status_info              = std::move(pdcp_sn_status_info)};
}

/// Converts an ASN.1 DRB to setup mod item to its E1AP representation.
inline e1ap_drb_to_setup_item_ng_ran
asn1_to_e1ap_drb_to_setup_mod_item(const asn1::e1ap::drb_to_setup_mod_item_ng_ran_s& asn1_drb_to_setup_mod_item)
{
  // Fill cell group info.
  std::vector<e1ap_cell_group_info_item> cell_group_info =
      e1ap_asn1_to_cell_group_info(asn1_drb_to_setup_mod_item.cell_group_info);

  // Fill flow map info.
  slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item> qos_flow_info_to_be_setup =
      e1ap_asn1_to_flow_map_info(asn1_drb_to_setup_mod_item.flow_map_info);

  // Fill DRB data forwarding info request.
  std::optional<e1ap_data_forwarding_info_request> drb_data_forwarding_info_request;
  if (asn1_drb_to_setup_mod_item.drb_data_forwarding_info_request_present) {
    drb_data_forwarding_info_request =
        e1ap_asn1_to_data_forwarding_info_request(asn1_drb_to_setup_mod_item.drb_data_forwarding_info_request);
  }

  // Fill DRB inactivity timer.
  std::optional<std::chrono::seconds> drb_inactivity_timer;
  if (asn1_drb_to_setup_mod_item.drb_inactivity_timer_present) {
    drb_inactivity_timer = std::chrono::seconds(asn1_drb_to_setup_mod_item.drb_inactivity_timer);
  }

  // Fill PDCP SN status info.
  std::optional<e1ap_pdcp_sn_status_info> pdcp_sn_status_info;
  if (asn1_drb_to_setup_mod_item.pdcp_sn_status_info_present) {
    pdcp_sn_status_info = e1ap_asn1_to_pdcp_sn_status_info(asn1_drb_to_setup_mod_item.pdcp_sn_status_info);
  }

  return e1ap_drb_to_setup_item_ng_ran{.drb_id          = uint_to_drb_id(asn1_drb_to_setup_mod_item.drb_id),
                                       .sdap_cfg        = e1ap_asn1_to_sdap_config(asn1_drb_to_setup_mod_item.sdap_cfg),
                                       .pdcp_cfg        = e1ap_asn1_to_pdcp_config(asn1_drb_to_setup_mod_item.pdcp_cfg),
                                       .cell_group_info = std::move(cell_group_info),
                                       .qos_flow_info_to_be_setup        = std::move(qos_flow_info_to_be_setup),
                                       .drb_data_forwarding_info_request = std::move(drb_data_forwarding_info_request),
                                       .drb_inactivity_timer             = drb_inactivity_timer,
                                       .pdcp_sn_status_info              = std::move(pdcp_sn_status_info)};
}

/// \brief Converts an ASN.1 PDU session resource to setup item to its E1AP representation.
///
/// Returns std::nullopt if the PDU session type is not supported.
inline std::optional<e1ap_pdu_session_res_to_setup_item>
asn1_to_e1ap_pdu_session_res_to_setup_item(const asn1::e1ap::pdu_session_res_to_setup_item_s& asn1_item)
{
  // Fill PDU session type.
  std::optional<pdu_session_type_t> pdu_session_type = asn1_to_pdu_session_type(asn1_item.pdu_session_type);
  if (!pdu_session_type.has_value()) {
    return std::nullopt;
  }

  // Fill security indication.
  std::optional<security_indication_t> security_ind = asn1_to_security_indication(asn1_item.security_ind);
  if (!security_ind.has_value()) {
    return std::nullopt;
  }

  // Fill DRB to set up list NG-RAN.
  slotted_id_vector<drb_id_t, e1ap_drb_to_setup_item_ng_ran> drb_to_setup_list_ng_ran;
  for (const auto& asn1_drb_to_setup_item : asn1_item.drb_to_setup_list_ng_ran) {
    drb_to_setup_list_ng_ran.emplace(uint_to_drb_id(asn1_drb_to_setup_item.drb_id),
                                     asn1_to_e1ap_drb_to_setup_item(asn1_drb_to_setup_item));
  }

  // Fill PDU session resource DL aggregate maximum bit rate.
  std::optional<uint64_t> pdu_session_res_dl_ambr;
  if (asn1_item.pdu_session_res_dl_ambr_present) {
    pdu_session_res_dl_ambr = asn1_item.pdu_session_res_dl_ambr;
  }

  // Fill PDU session data forwarding info request.
  std::optional<e1ap_data_forwarding_info_request> pdu_session_data_forwarding_info_request;
  if (asn1_item.pdu_session_data_forwarding_info_request_present) {
    pdu_session_data_forwarding_info_request =
        e1ap_asn1_to_data_forwarding_info_request(asn1_item.pdu_session_data_forwarding_info_request);
  }

  // Fill PDU session inactivity timer.
  std::optional<std::chrono::seconds> pdu_session_inactivity_timer;
  if (asn1_item.pdu_session_inactivity_timer_present) {
    pdu_session_inactivity_timer = std::chrono::seconds(asn1_item.pdu_session_inactivity_timer);
  }

  // Fill existing allocated NG DL UP TNL info.
  std::optional<up_transport_layer_info> existing_allocated_ng_dl_up_tnl_info;
  if (asn1_item.existing_allocated_ng_dl_up_tnl_info_present) {
    existing_allocated_ng_dl_up_tnl_info =
        asn1_to_up_transport_layer_info(asn1_item.existing_allocated_ng_dl_up_tnl_info);
  }

  // Fill network instance.
  std::optional<uint16_t> network_instance;
  if (asn1_item.network_instance_present) {
    network_instance = asn1_item.network_instance;
  }

  return e1ap_pdu_session_res_to_setup_item{
      .pdu_session_id                           = uint_to_pdu_session_id(asn1_item.pdu_session_id),
      .pdu_session_type                         = *pdu_session_type,
      .snssai                                   = e1ap_asn1_to_snssai(asn1_item.snssai),
      .ng_ul_up_tnl_info                        = asn1_to_up_transport_layer_info(asn1_item.ng_ul_up_tnl_info),
      .security_ind                             = *security_ind,
      .drb_to_setup_list_ng_ran                 = std::move(drb_to_setup_list_ng_ran),
      .pdu_session_res_dl_ambr                  = pdu_session_res_dl_ambr,
      .pdu_session_data_forwarding_info_request = std::move(pdu_session_data_forwarding_info_request),
      .pdu_session_inactivity_timer             = pdu_session_inactivity_timer,
      .existing_allocated_ng_dl_up_tnl_info     = std::move(existing_allocated_ng_dl_up_tnl_info),
      .network_instance                         = network_instance};
}

/// \brief Converts an ASN.1 Bearer Context Setup Request to its E1AP representation.
///
/// Returns std::nullopt if the request contains a PDU session type that is not supported.
inline std::optional<e1ap_bearer_context_setup_request>
asn1_to_e1ap_bearer_context_setup_request(const asn1::e1ap::bearer_context_setup_request_s& asn1_request,
                                          cu_up_e1_index_t                                  e1_index)
{
  const auto& asn1_security_algorithm = asn1_request->security_info.security_algorithm;
  const auto& asn1_up_security_key    = asn1_request->security_info.up_securitykey;

  // Fill security info.
  std::optional<ocudu::security::integrity_algorithm> integrity_protection_algorithm;
  if (asn1_security_algorithm.integrity_protection_algorithm_present) {
    integrity_protection_algorithm =
        e1ap_asn1_to_integrity_algorithm(asn1_security_algorithm.integrity_protection_algorithm);
  }
  e1ap_security_info security_info{
      .security_algorithm = {.ciphering_algo =
                                 e1ap_asn1_to_ciphering_algorithm(asn1_security_algorithm.ciphering_algorithm),
                             .integrity_protection_algorithm = integrity_protection_algorithm},
      .up_security_key    = {.encryption_key           = asn1_up_security_key.encryption_key.copy(),
                             .integrity_protection_key = asn1_up_security_key.integrity_protection_key.copy()}};

  // Fill the availability of a direct forwarding path (TS 37.483 section 9.3.1.98). Only an intra-system direct path
  // is handled, since this node hands over within 5GS.
  std::optional<bool> direct_forwarding_path_available;
  if (asn1_request->direct_forwarding_path_availability_present) {
    direct_forwarding_path_available =
        asn1_request->direct_forwarding_path_availability ==
        asn1::e1ap::direct_forwarding_path_availability_opts::intra_sys_direct_path_available;
  }

  // Fill UE DL maximum integrity protection data rate.
  std::optional<uint64_t> ue_dl_maximum_integrity_protected_data_rate;
  if (asn1_request->ue_dl_max_integrity_protected_data_rate_present) {
    ue_dl_maximum_integrity_protected_data_rate = asn1_request->ue_dl_max_integrity_protected_data_rate;
  }

  // Fill activity notification level.
  const activity_notification_level_t activity_notif_level =
      asn1_to_activity_notification_level(asn1_request->activity_notif_level.value);

  // Fill UE inactivity timer.
  std::optional<std::chrono::seconds> ue_inactivity_timer;
  if (activity_notif_level == activity_notification_level_t::ue || asn1_request->ue_inactivity_timer_present) {
    ue_inactivity_timer = std::chrono::seconds(asn1_request->ue_inactivity_timer);
  }

  // Fill PDU session resource to setup list.
  slotted_id_vector<pdu_session_id_t, e1ap_pdu_session_res_to_setup_item> pdu_session_res_to_setup_list;
  for (const auto& asn1_pdu_session_res_item :
       asn1_request->sys_bearer_context_setup_request.ng_ran_bearer_context_setup_request()
           .pdu_session_res_to_setup_list) {
    std::optional<e1ap_pdu_session_res_to_setup_item> pdu_session_res_item =
        asn1_to_e1ap_pdu_session_res_to_setup_item(asn1_pdu_session_res_item);
    if (!pdu_session_res_item.has_value()) {
      return std::nullopt;
    }
    pdu_session_res_to_setup_list.emplace(uint_to_pdu_session_id(asn1_pdu_session_res_item.pdu_session_id),
                                          std::move(*pdu_session_res_item));
  }

  return e1ap_bearer_context_setup_request{
      .e1_index                                    = e1_index,
      .security_info                               = std::move(security_info),
      .ue_dl_aggregate_maximum_bit_rate            = asn1_request->ue_dl_aggr_max_bit_rate,
      .ue_dl_maximum_integrity_protected_data_rate = ue_dl_maximum_integrity_protected_data_rate,
      .serving_plmn                     = bcd_helper::plmn_bcd_to_string(asn1_request->serving_plmn.to_number()),
      .pdu_session_res_to_setup_list    = std::move(pdu_session_res_to_setup_list),
      .activity_notif_level             = activity_notif_level,
      .ue_inactivity_timer              = ue_inactivity_timer,
      .direct_forwarding_path_available = direct_forwarding_path_available};
}

/// Converts an E1AP Bearer Context Setup Response to its ASN.1 representation.
inline asn1::e1ap::sys_bearer_context_setup_resp_c
e1ap_bearer_context_setup_response_to_asn1(const e1ap_bearer_context_setup_response& response)
{
  // ASN.1 choice types are only set through their set_*() methods.
  asn1::e1ap::sys_bearer_context_setup_resp_c asn1_response;
  auto& asn1_bearer_context_setup_response = asn1_response.set_ng_ran_bearer_context_setup_resp();

  // Fill PDU Session Resource Setup List.
  for (const auto& res_setup_item : response.pdu_session_resource_setup_list) {
    // Fill NG DL UP TNL Info.
    asn1::e1ap::up_tnl_info_c asn1_ng_dl_up_tnl_info;
    up_transport_layer_info_to_asn1(asn1_ng_dl_up_tnl_info, res_setup_item.ng_dl_up_tnl_info);

    // Fill DRB Setup List NG-RAN.
    auto asn1_drb_setup_list_ng_ran =
        e1ap_drb_item_list_to_asn1<asn1::e1ap::drb_setup_item_ng_ran_s>(res_setup_item.drb_setup_list_ng_ran);

    // Fill DRB Failed List NG-RAN.
    auto asn1_drb_failed_list_ng_ran =
        e1ap_drb_failed_item_list_to_asn1<asn1::e1ap::drb_failed_item_ng_ran_s>(res_setup_item.drb_failed_list_ng_ran);

    // Fill Security Result.
    asn1::e1ap::security_result_s asn1_security_result;
    if (res_setup_item.security_result.has_value()) {
      asn1_security_result = security_result_to_asn1(*res_setup_item.security_result);
    }

    // Fill PDU Session Data Forwarding Info Response.
    asn1::e1ap::data_forwarding_info_s asn1_data_forwarding_info_resp;
    if (res_setup_item.pdu_session_data_forwarding_info_resp.has_value()) {
      asn1_data_forwarding_info_resp =
          e1ap_data_forwarding_info_to_asn1(*res_setup_item.pdu_session_data_forwarding_info_resp);
    }

    // Fill NG DL UP Unchanged.
    asn1::e1ap::pdu_session_res_setup_item_s::ng_dl_up_unchanged_e_ asn1_ng_dl_up_unchanged;
    if (res_setup_item.ng_dl_up_unchanged.has_value()) {
      if (*res_setup_item.ng_dl_up_unchanged) {
        asn1_ng_dl_up_unchanged.value =
            asn1::e1ap::pdu_session_res_setup_item_s::ng_dl_up_unchanged_opts::options::true_value;
      } else {
        asn1_ng_dl_up_unchanged.value =
            asn1::e1ap::pdu_session_res_setup_item_s::ng_dl_up_unchanged_opts::options::nulltype;
      }
    }

    asn1_bearer_context_setup_response.pdu_session_res_setup_list.push_back(asn1::e1ap::pdu_session_res_setup_item_s{
        .security_result_present = res_setup_item.security_result.has_value(),
        .pdu_session_data_forwarding_info_resp_present =
            res_setup_item.pdu_session_data_forwarding_info_resp.has_value(),
        .ng_dl_up_unchanged_present            = res_setup_item.ng_dl_up_unchanged.has_value(),
        .ie_exts_present                       = false,
        .pdu_session_id                        = to_underlying(res_setup_item.pdu_session_id),
        .security_result                       = asn1_security_result,
        .ng_dl_up_tnl_info                     = asn1_ng_dl_up_tnl_info,
        .pdu_session_data_forwarding_info_resp = asn1_data_forwarding_info_resp,
        .ng_dl_up_unchanged                    = asn1_ng_dl_up_unchanged,
        .drb_setup_list_ng_ran                 = std::move(asn1_drb_setup_list_ng_ran),
        .drb_failed_list_ng_ran                = std::move(asn1_drb_failed_list_ng_ran),
        .ie_exts                               = {}});
  }

  // Fill PDU session res failed list.
  if (!response.pdu_session_resource_failed_list.empty()) {
    asn1_bearer_context_setup_response.pdu_session_res_failed_list_present = true;
    for (const auto& failed_item : response.pdu_session_resource_failed_list) {
      asn1_bearer_context_setup_response.pdu_session_res_failed_list.push_back(
          asn1::e1ap::pdu_session_res_failed_item_s{.ie_exts_present = false,
                                                    .pdu_session_id  = to_underlying(failed_item.pdu_session_id),
                                                    .cause           = cause_to_asn1(failed_item.cause),
                                                    .ie_exts         = {}});
    }
  }

  return asn1_response;
}

/// Converts an ASN.1 DRB to modify item to its E1AP representation.
inline e1ap_drb_to_modify_item_ng_ran
asn1_to_e1ap_drb_to_modify_item(const asn1::e1ap::drb_to_modify_item_ng_ran_s& asn1_drb_to_mod_item)
{
  // Fill SDAP config.
  std::optional<sdap_config_t> sdap_cfg;
  if (asn1_drb_to_mod_item.sdap_cfg_present) {
    sdap_cfg = e1ap_asn1_to_sdap_config(asn1_drb_to_mod_item.sdap_cfg);
  }

  // Fill PDCP config.
  std::optional<e1ap_pdcp_config> pdcp_cfg;
  if (asn1_drb_to_mod_item.pdcp_cfg_present) {
    pdcp_cfg = e1ap_asn1_to_pdcp_config(asn1_drb_to_mod_item.pdcp_cfg);
  }

  // Fill DRB data forwarding info.
  std::optional<e1ap_data_forwarding_info> drb_data_forwarding_info;
  if (asn1_drb_to_mod_item.drb_data_forwarding_info_present) {
    drb_data_forwarding_info = e1ap_asn1_to_data_forwarding_info(asn1_drb_to_mod_item.drb_data_forwarding_info);
  }

  // Fill PDCP SN status request.
  std::optional<bool> pdcp_sn_status_request;
  if (asn1_drb_to_mod_item.pdcp_sn_status_request_present) {
    pdcp_sn_status_request = asn1_drb_to_mod_item.pdcp_sn_status_request.to_string();
  }

  // Fill DL UP params.
  std::vector<e1ap_up_params_item> dl_up_params;
  for (const auto& asn1_dl_up_param : asn1_drb_to_mod_item.dl_up_params) {
    dl_up_params.push_back(
        e1ap_up_params_item{.up_tnl_info   = asn1_to_up_transport_layer_info(asn1_dl_up_param.up_tnl_info),
                            .cell_group_id = asn1_dl_up_param.cell_group_id});
  }

  // Fill cell group to add, to modify and to remove.
  std::vector<e1ap_cell_group_info_item> cell_group_to_add =
      e1ap_asn1_to_cell_group_info(asn1_drb_to_mod_item.cell_group_to_add);
  std::vector<e1ap_cell_group_info_item> cell_group_to_modify =
      e1ap_asn1_to_cell_group_info(asn1_drb_to_mod_item.cell_group_to_modify);
  std::vector<e1ap_cell_group_info_item> cell_group_to_rem =
      e1ap_asn1_to_cell_group_info(asn1_drb_to_mod_item.cell_group_to_rem);

  // Fill flow map info.
  slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item> flow_map_info =
      e1ap_asn1_to_flow_map_info(asn1_drb_to_mod_item.flow_map_info);

  // Fill DRB inactivity timer.
  std::optional<uint16_t> drb_inactivity_timer;
  if (asn1_drb_to_mod_item.drb_inactivity_timer_present) {
    drb_inactivity_timer = asn1_drb_to_mod_item.drb_inactivity_timer;
  }

  // Fill PDCP SN status info.
  std::optional<e1ap_pdcp_sn_status_info> pdcp_sn_status_info;
  if (asn1_drb_to_mod_item.pdcp_sn_status_info_present) {
    pdcp_sn_status_info = e1ap_asn1_to_pdcp_sn_status_info(asn1_drb_to_mod_item.pdcp_sn_status_info);
  }

  return e1ap_drb_to_modify_item_ng_ran{.drb_id                   = uint_to_drb_id(asn1_drb_to_mod_item.drb_id),
                                        .sdap_cfg                 = std::move(sdap_cfg),
                                        .pdcp_cfg                 = std::move(pdcp_cfg),
                                        .drb_data_forwarding_info = std::move(drb_data_forwarding_info),
                                        .pdcp_sn_status_request   = pdcp_sn_status_request,
                                        .pdcp_sn_status_info      = std::move(pdcp_sn_status_info),
                                        .dl_up_params             = std::move(dl_up_params),
                                        .cell_group_to_add        = std::move(cell_group_to_add),
                                        .cell_group_to_modify     = std::move(cell_group_to_modify),
                                        .cell_group_to_rem        = std::move(cell_group_to_rem),
                                        .flow_map_info            = std::move(flow_map_info),
                                        .drb_inactivity_timer     = drb_inactivity_timer};
}

/// \brief Converts an ASN.1 PDU session resource to setup mod item to its E1AP representation.
///
/// Returns std::nullopt if the PDU session type is not supported.
inline std::optional<e1ap_pdu_session_res_to_setup_item>
asn1_to_e1ap_pdu_session_res_to_setup_mod_item(const asn1::e1ap::pdu_session_res_to_setup_mod_item_s& asn1_item)
{
  // Fill PDU session type.
  std::optional<pdu_session_type_t> pdu_session_type = asn1_to_pdu_session_type(asn1_item.pdu_session_type);
  if (!pdu_session_type.has_value()) {
    return std::nullopt;
  }

  // Fill security indication.
  std::optional<security_indication_t> security_ind = asn1_to_security_indication(asn1_item.security_ind);
  if (!security_ind.has_value()) {
    return std::nullopt;
  }

  // Fill DRB to set up mod list NG-RAN.
  slotted_id_vector<drb_id_t, e1ap_drb_to_setup_item_ng_ran> drb_to_setup_list_ng_ran;
  for (const auto& asn1_drb_to_setup_mod_item : asn1_item.drb_to_setup_mod_list_ng_ran) {
    drb_to_setup_list_ng_ran.emplace(uint_to_drb_id(asn1_drb_to_setup_mod_item.drb_id),
                                     asn1_to_e1ap_drb_to_setup_mod_item(asn1_drb_to_setup_mod_item));
  }

  // Fill PDU session res ambr.
  std::optional<uint64_t> pdu_session_res_dl_ambr;
  if (asn1_item.pdu_session_res_ambr_present) {
    pdu_session_res_dl_ambr = asn1_item.pdu_session_res_ambr;
  }

  // Fill PDU session data forwarding info request.
  std::optional<e1ap_data_forwarding_info_request> pdu_session_data_forwarding_info_request;
  if (asn1_item.pdu_session_data_forwarding_info_request_present) {
    pdu_session_data_forwarding_info_request =
        e1ap_asn1_to_data_forwarding_info_request(asn1_item.pdu_session_data_forwarding_info_request);
  }

  // Fill PDU session inactivity timer.
  std::optional<std::chrono::seconds> pdu_session_inactivity_timer;
  if (asn1_item.pdu_session_inactivity_timer_present) {
    pdu_session_inactivity_timer = std::chrono::seconds(asn1_item.pdu_session_inactivity_timer);
  }

  return e1ap_pdu_session_res_to_setup_item{
      .pdu_session_id                           = uint_to_pdu_session_id(asn1_item.pdu_session_id),
      .pdu_session_type                         = *pdu_session_type,
      .snssai                                   = e1ap_asn1_to_snssai(asn1_item.snssai),
      .ng_ul_up_tnl_info                        = asn1_to_up_transport_layer_info(asn1_item.ng_ul_up_tnl_info),
      .security_ind                             = *security_ind,
      .drb_to_setup_list_ng_ran                 = std::move(drb_to_setup_list_ng_ran),
      .pdu_session_res_dl_ambr                  = pdu_session_res_dl_ambr,
      .pdu_session_data_forwarding_info_request = std::move(pdu_session_data_forwarding_info_request),
      .pdu_session_inactivity_timer             = pdu_session_inactivity_timer,
      .existing_allocated_ng_dl_up_tnl_info     = std::nullopt,
      .network_instance                         = std::nullopt};
}

/// Converts an ASN.1 PDU session resource to modify item to its E1AP representation.
inline e1ap_pdu_session_res_to_modify_item
asn1_to_e1ap_pdu_session_res_to_modify_item(const asn1::e1ap::pdu_session_res_to_modify_item_s& asn1_item)
{
  // Fill NG UL UP transport layer information (updated UPF endpoint, e.g. after Xn path switch).
  std::optional<up_transport_layer_info> ng_ul_up_tnl_info;
  if (asn1_item.ng_ul_up_tnl_info_present) {
    ng_ul_up_tnl_info = asn1_to_up_transport_layer_info(asn1_item.ng_ul_up_tnl_info);
  }

  // Fill PDU session data forwarding info.
  std::optional<e1ap_data_forwarding_info> pdu_session_data_forwarding_info;
  if (asn1_item.pdu_session_data_forwarding_info_present) {
    pdu_session_data_forwarding_info = e1ap_asn1_to_data_forwarding_info(asn1_item.pdu_session_data_forwarding_info);
  }

  // Fill DRB to set up list.
  slotted_id_vector<drb_id_t, e1ap_drb_to_setup_item_ng_ran> drb_to_setup_list_ng_ran;
  for (const auto& asn1_drb_to_setup_item : asn1_item.drb_to_setup_list_ng_ran) {
    drb_to_setup_list_ng_ran.emplace(uint_to_drb_id(asn1_drb_to_setup_item.drb_id),
                                     asn1_to_e1ap_drb_to_setup_item(asn1_drb_to_setup_item));
  }

  // Fill DRB to modify list.
  slotted_id_vector<drb_id_t, e1ap_drb_to_modify_item_ng_ran> drb_to_modify_list_ng_ran;
  for (const auto& asn1_drb_to_mod_item : asn1_item.drb_to_modify_list_ng_ran) {
    drb_to_modify_list_ng_ran.emplace(uint_to_drb_id(asn1_drb_to_mod_item.drb_id),
                                      asn1_to_e1ap_drb_to_modify_item(asn1_drb_to_mod_item));
  }

  // Fill DRB to rem list.
  std::vector<drb_id_t> drb_to_rem_list_ng_ran;
  for (const auto& asn1_drb_to_rem_item : asn1_item.drb_to_rem_list_ng_ran) {
    drb_to_rem_list_ng_ran.push_back(uint_to_drb_id(asn1_drb_to_rem_item.drb_id));
  }

  return e1ap_pdu_session_res_to_modify_item{.pdu_session_id = uint_to_pdu_session_id(asn1_item.pdu_session_id),
                                             .security_ind   = std::nullopt,
                                             .pdu_session_res_dl_ambr                  = std::nullopt,
                                             .ng_ul_up_tnl_info                        = std::move(ng_ul_up_tnl_info),
                                             .pdu_session_data_forwarding_info_request = std::nullopt,
                                             .pdu_session_data_forwarding_info =
                                                 std::move(pdu_session_data_forwarding_info),
                                             .pdu_session_inactivity_timer = std::nullopt,
                                             .network_instance             = std::nullopt,
                                             .drb_to_setup_list_ng_ran     = std::move(drb_to_setup_list_ng_ran),
                                             .drb_to_modify_list_ng_ran    = std::move(drb_to_modify_list_ng_ran),
                                             .drb_to_rem_list_ng_ran       = std::move(drb_to_rem_list_ng_ran),
                                             .drb_to_setup_mod_list_ng_ran = {}};
}

/// \brief Converts an ASN.1 NG-RAN Bearer Context Modification Request to its E1AP representation.
///
/// Returns std::nullopt if the request contains a PDU session type that is not supported.
inline std::optional<e1ap_ng_ran_bearer_context_mod_request> asn1_to_e1ap_ng_ran_bearer_context_mod_request(
    const asn1::e1ap::ng_ran_bearer_context_mod_request_container& asn1_ng_ran_request)
{
  // Fill PDU session res to set up mod list.
  slotted_id_vector<pdu_session_id_t, e1ap_pdu_session_res_to_setup_item> pdu_session_res_to_setup_mod_list;
  if (asn1_ng_ran_request.pdu_session_res_to_setup_mod_list_present) {
    for (const auto& asn1_res_to_setup_mod_item : asn1_ng_ran_request.pdu_session_res_to_setup_mod_list) {
      std::optional<e1ap_pdu_session_res_to_setup_item> pdu_session_res_to_setup_mod_item =
          asn1_to_e1ap_pdu_session_res_to_setup_mod_item(asn1_res_to_setup_mod_item);
      if (!pdu_session_res_to_setup_mod_item.has_value()) {
        return std::nullopt;
      }
      pdu_session_res_to_setup_mod_list.emplace(uint_to_pdu_session_id(asn1_res_to_setup_mod_item.pdu_session_id),
                                                std::move(*pdu_session_res_to_setup_mod_item));
    }
  }

  // Fill PDU session res to modify list.
  slotted_id_vector<pdu_session_id_t, e1ap_pdu_session_res_to_modify_item> pdu_session_res_to_modify_list;
  if (asn1_ng_ran_request.pdu_session_res_to_modify_list_present) {
    for (const auto& asn1_res_to_mod_item : asn1_ng_ran_request.pdu_session_res_to_modify_list) {
      pdu_session_res_to_modify_list.emplace(uint_to_pdu_session_id(asn1_res_to_mod_item.pdu_session_id),
                                             asn1_to_e1ap_pdu_session_res_to_modify_item(asn1_res_to_mod_item));
    }
  }

  // Fill PDU session res to rem list.
  std::vector<pdu_session_id_t> pdu_session_res_to_rem_list;
  if (asn1_ng_ran_request.pdu_session_res_to_rem_list_present) {
    for (const auto& asn1_res_to_rem_item : asn1_ng_ran_request.pdu_session_res_to_rem_list) {
      pdu_session_res_to_rem_list.push_back(uint_to_pdu_session_id(asn1_res_to_rem_item.pdu_session_id));
    }
  }

  return e1ap_ng_ran_bearer_context_mod_request{
      .pdu_session_res_to_setup_mod_list = std::move(pdu_session_res_to_setup_mod_list),
      .pdu_session_res_to_modify_list    = std::move(pdu_session_res_to_modify_list),
      .pdu_session_res_to_rem_list       = std::move(pdu_session_res_to_rem_list)};
}

/// \brief Converts an ASN.1 Bearer Context Modification Request to its E1AP representation.
///
/// Returns std::nullopt if the request contains a PDU session type that is not supported.
inline std::optional<e1ap_bearer_context_modification_request>
asn1_to_e1ap_bearer_context_modification_request(const asn1::e1ap::bearer_context_mod_request_s& asn1_request,
                                                 cu_up_ue_index_t                                ue_index)
{
  // Fill security info.
  std::optional<e1ap_security_info> security_info;
  if (asn1_request->security_info_present) {
    const auto& asn1_security_algorithm = asn1_request->security_info.security_algorithm;
    const auto& asn1_up_security_key    = asn1_request->security_info.up_securitykey;

    security_info = e1ap_security_info{
        .security_algorithm = {.ciphering_algo =
                                   e1ap_asn1_to_ciphering_algorithm(asn1_security_algorithm.ciphering_algorithm),
                               .integrity_protection_algorithm = e1ap_asn1_to_integrity_algorithm(
                                   asn1_security_algorithm.integrity_protection_algorithm)},
        .up_security_key    = {.encryption_key           = asn1_up_security_key.encryption_key.copy(),
                               .integrity_protection_key = asn1_up_security_key.integrity_protection_key.copy()}};
  }

  // Fill UE DL aggregate max bit rate.
  std::optional<uint64_t> ue_dl_aggr_max_bit_rate;
  if (asn1_request->ue_dl_aggr_max_bit_rate_present) {
    ue_dl_aggr_max_bit_rate = asn1_request->ue_dl_aggr_max_bit_rate;
  }

  // Fill UE DL max integrity protected data rate.
  std::optional<uint64_t> ue_dl_max_integrity_protected_data_rate;
  if (asn1_request->ue_dl_max_integrity_protected_data_rate_present) {
    ue_dl_max_integrity_protected_data_rate = asn1_request->ue_dl_max_integrity_protected_data_rate;
  }

  // Fill bearer context status change.
  std::optional<e1ap_bearer_context_status_change> bearer_context_status_change;
  if (asn1_request->bearer_context_status_change_present) {
    bearer_context_status_change =
        static_cast<e1ap_bearer_context_status_change>(static_cast<int>(asn1_request->bearer_context_status_change));
  }

  // Fill new UL TNL info required.
  std::optional<bool> new_ul_tnl_info_required;
  if (asn1_request->new_ul_tnl_info_required_present) {
    new_ul_tnl_info_required =
        asn1_request->new_ul_tnl_info_required.value == asn1::e1ap::new_ul_tnl_info_required_opts::options::required;
  }

  // Fill UE inactivity timer.
  std::optional<std::chrono::seconds> ue_inactivity_timer;
  if (asn1_request->ue_inactivity_timer_present) {
    ue_inactivity_timer = std::chrono::seconds(asn1_request->ue_inactivity_timer);
  }

  // Fill data discard required.
  std::optional<bool> data_discard_required;
  if (asn1_request->data_discard_required_present) {
    data_discard_required =
        asn1_request->data_discard_required.value == asn1::e1ap::data_discard_required_opts::required;
  }

  // Fill NG-RAN bearer context mod.
  std::optional<e1ap_ng_ran_bearer_context_mod_request> ng_ran_bearer_context_mod_request;
  if (asn1_request->sys_bearer_context_mod_request_present) {
    ng_ran_bearer_context_mod_request = asn1_to_e1ap_ng_ran_bearer_context_mod_request(
        asn1_request->sys_bearer_context_mod_request.ng_ran_bearer_context_mod_request());
    if (!ng_ran_bearer_context_mod_request.has_value()) {
      return std::nullopt;
    }
  }

  // Fill RAN UE ID.
  std::optional<ran_ue_id_t> ran_ue_id;
  if (asn1_request->ran_ue_id_present) {
    ran_ue_id = uint_to_ran_ue_id(asn1_request->ran_ue_id.to_number());
  }

  // Fill gNB DU ID.
  std::optional<uint64_t> gnb_du_id;
  if (asn1_request->gnb_du_id_present) {
    gnb_du_id = asn1_request->gnb_du_id;
  }

  // Fill activity notif level.
  std::optional<e1ap_activity_notif_level> activity_notif_level;
  if (asn1_request->activity_notif_level_present) {
    activity_notif_level = static_cast<e1ap_activity_notif_level>(static_cast<int>(asn1_request->activity_notif_level));
  }

  return e1ap_bearer_context_modification_request{
      .ue_index                                = ue_index,
      .security_info                           = std::move(security_info),
      .ue_dl_aggr_max_bit_rate                 = ue_dl_aggr_max_bit_rate,
      .ue_dl_max_integrity_protected_data_rate = ue_dl_max_integrity_protected_data_rate,
      .bearer_context_status_change            = bearer_context_status_change,
      .new_ul_tnl_info_required                = new_ul_tnl_info_required,
      .ue_inactivity_timer                     = ue_inactivity_timer,
      .data_discard_required                   = data_discard_required,
      .ng_ran_bearer_context_mod_request       = std::move(ng_ran_bearer_context_mod_request),
      .ran_ue_id                               = ran_ue_id,
      .gnb_du_id                               = gnb_du_id,
      .activity_notif_level                    = activity_notif_level};
}

/// Converts an E1AP DRB modified item to its ASN.1 representation.
inline asn1::e1ap::drb_modified_item_ng_ran_s
e1ap_drb_modified_item_to_asn1(const e1ap_drb_modified_item_ng_ran& drb_modified_item)
{
  // Fill UL UP transport params.
  asn1::e1ap::up_params_l asn1_ul_up_transport_params;
  for (const auto& ul_up_transport_param : drb_modified_item.ul_up_transport_params) {
    asn1::e1ap::up_tnl_info_c asn1_up_tnl_info;
    up_transport_layer_info_to_asn1(asn1_up_tnl_info, ul_up_transport_param.up_tnl_info);
    asn1_ul_up_transport_params.push_back(asn1::e1ap::up_params_item_s{
        .ie_exts_present = false, .up_tnl_info = asn1_up_tnl_info, .cell_group_id = 0, .ie_exts = {}});
  }

  // Fill PDCP SN status info.
  asn1::e1ap::pdcp_sn_status_info_s asn1_pdcp_sn_status_info;
  if (drb_modified_item.pdcp_sn_status_info.has_value()) {
    const auto& pdcp_status_transfer_ul = drb_modified_item.pdcp_sn_status_info->pdcp_status_transfer_ul;
    const auto& pdcp_status_transfer_dl = drb_modified_item.pdcp_sn_status_info->pdcp_status_transfer_dl;

    // Fill PDCP status transfer UL.
    asn1::bounded_bitstring<1, 131072, false, true> asn1_receive_status_of_pdcp_sdu;
    if (pdcp_status_transfer_ul.receive_status_of_pdcp_sdu.has_value()) {
      asn1_receive_status_of_pdcp_sdu.from_number(*pdcp_status_transfer_ul.receive_status_of_pdcp_sdu);
    }

    asn1_pdcp_sn_status_info = asn1::e1ap::pdcp_sn_status_info_s{
        .ie_ext_present          = false,
        .pdcp_status_transfer_ul = {.receive_statusof_pdcp_sdu_present =
                                        pdcp_status_transfer_ul.receive_status_of_pdcp_sdu.has_value(),
                                    .ie_ext_present            = false,
                                    .receive_statusof_pdcp_sdu = asn1_receive_status_of_pdcp_sdu,
                                    .count_value               = {.ie_exts_present = false,
                                                                  .pdcp_sn         = pdcp_status_transfer_ul.count_value.pdcp_sn,
                                                                  .hfn             = pdcp_status_transfer_ul.count_value.hfn,
                                                                  .ie_exts         = {}},
                                    .ie_ext                    = {}},
        // Fill PDCP status transfer DL.
        .pdcp_status_transfer_dl = {.ie_exts_present = false,
                                    .pdcp_sn         = pdcp_status_transfer_dl.pdcp_sn,
                                    .hfn             = pdcp_status_transfer_dl.hfn,
                                    .ie_exts         = {}},
        .ie_ext                  = {}};
  }

  // Fill flow setup list.
  asn1::e1ap::qos_flow_list_l asn1_flow_setup_list;
  for (const auto& qos_flow_item : drb_modified_item.flow_setup_list) {
    asn1_flow_setup_list.push_back(asn1::e1ap::qos_flow_item_s{
        .ie_exts_present = false, .qos_flow_id = to_underlying(qos_flow_item.qos_flow_id), .ie_exts = {}});
  }

  // Fill flow failed list.
  asn1::e1ap::qos_flow_failed_list_l asn1_flow_failed_list;
  for (const auto& flow_failed_item : drb_modified_item.flow_failed_list) {
    asn1_flow_failed_list.push_back(
        asn1::e1ap::qos_flow_failed_item_s{.ie_exts_present = false,
                                           .qos_flow_id     = to_underlying(flow_failed_item.qos_flow_id),
                                           .cause           = {},
                                           .ie_exts         = {}});
  }

  return asn1::e1ap::drb_modified_item_ng_ran_s{.pdcp_sn_status_info_present =
                                                    drb_modified_item.pdcp_sn_status_info.has_value(),
                                                .ie_exts_present        = false,
                                                .drb_id                 = to_underlying(drb_modified_item.drb_id),
                                                .ul_up_transport_params = std::move(asn1_ul_up_transport_params),
                                                .pdcp_sn_status_info    = std::move(asn1_pdcp_sn_status_info),
                                                .flow_setup_list        = std::move(asn1_flow_setup_list),
                                                .flow_failed_list       = std::move(asn1_flow_failed_list),
                                                .ie_exts                = {}};
}

/// Converts an E1AP PDU session resource setup mod item to its ASN.1 representation.
inline asn1::e1ap::pdu_session_res_setup_mod_item_s
e1ap_pdu_session_res_setup_mod_item_to_asn1(const e1ap_pdu_session_resource_setup_modification_item& item)
{
  // Fill security result.
  asn1::e1ap::security_result_s asn1_security_result;
  if (item.security_result.has_value()) {
    asn1_security_result = security_result_to_asn1(*item.security_result);
  }

  // Fill NG DL UP TNL info.
  asn1::e1ap::up_tnl_info_c asn1_ng_dl_up_tnl_info;
  up_transport_layer_info_to_asn1(asn1_ng_dl_up_tnl_info, item.ng_dl_up_tnl_info);

  // Fill PDU session data forwarding info response.
  asn1::e1ap::data_forwarding_info_s asn1_data_forwarding_info_resp;
  if (item.pdu_session_data_forwarding_info_resp.has_value()) {
    asn1_data_forwarding_info_resp = e1ap_data_forwarding_info_to_asn1(*item.pdu_session_data_forwarding_info_resp);
  }

  // Fill DRB setup mod list NG-RAN.
  auto asn1_drb_setup_mod_list_ng_ran =
      e1ap_drb_item_list_to_asn1<asn1::e1ap::drb_setup_mod_item_ng_ran_s>(item.drb_setup_list_ng_ran);

  // Fill DRB failed mod list NG-RAN.
  auto asn1_drb_failed_mod_list_ng_ran =
      e1ap_drb_failed_item_list_to_asn1<asn1::e1ap::drb_failed_mod_item_ng_ran_s>(item.drb_failed_list_ng_ran);

  return asn1::e1ap::pdu_session_res_setup_mod_item_s{
      .security_result_present                       = item.security_result.has_value(),
      .pdu_session_data_forwarding_info_resp_present = item.pdu_session_data_forwarding_info_resp.has_value(),
      .ie_exts_present                               = false,
      .pdu_session_id                                = to_underlying(item.pdu_session_id),
      .security_result                               = asn1_security_result,
      .ng_dl_up_tnl_info                             = asn1_ng_dl_up_tnl_info,
      .pdu_session_data_forwarding_info_resp         = asn1_data_forwarding_info_resp,
      .drb_setup_mod_list_ng_ran                     = std::move(asn1_drb_setup_mod_list_ng_ran),
      .drb_failed_mod_list_ng_ran                    = std::move(asn1_drb_failed_mod_list_ng_ran),
      .ie_exts                                       = {}};
}

/// Converts an E1AP PDU session resource modified item to its ASN.1 representation.
inline asn1::e1ap::pdu_session_res_modified_item_s
e1ap_pdu_session_res_modified_item_to_asn1(const e1ap_pdu_session_resource_modified_item& item)
{
  // Fill NG DL UP TNL info.
  asn1::e1ap::up_tnl_info_c asn1_ng_dl_up_tnl_info;
  if (item.ng_dl_up_tnl_info.has_value()) {
    up_transport_layer_info_to_asn1(asn1_ng_dl_up_tnl_info, *item.ng_dl_up_tnl_info);
  }

  // Fill security result.
  asn1::e1ap::security_result_s asn1_security_result;
  if (item.security_result.has_value()) {
    asn1_security_result = security_result_to_asn1(*item.security_result);
  }

  // Fill PDU session data forwarding info response.
  asn1::e1ap::data_forwarding_info_s asn1_data_forwarding_info_resp;
  if (item.pdu_session_data_forwarding_info_resp.has_value()) {
    asn1_data_forwarding_info_resp = e1ap_data_forwarding_info_to_asn1(*item.pdu_session_data_forwarding_info_resp);
  }

  // Fill DRB setup list NG-RAN.
  auto asn1_drb_setup_list_ng_ran =
      e1ap_drb_item_list_to_asn1<asn1::e1ap::drb_setup_item_ng_ran_s>(item.drb_setup_list_ng_ran);

  // Fill DRB failed list NG-RAN.
  auto asn1_drb_failed_list_ng_ran =
      e1ap_drb_failed_item_list_to_asn1<asn1::e1ap::drb_failed_item_ng_ran_s>(item.drb_failed_list_ng_ran);

  // Fill DRB modified list NG-RAN.
  asn1::e1ap::drb_modified_list_ng_ran_l asn1_drb_modified_list_ng_ran;
  for (const auto& drb_modified_item : item.drb_modified_list_ng_ran) {
    asn1_drb_modified_list_ng_ran.push_back(e1ap_drb_modified_item_to_asn1(drb_modified_item));
  }

  // Fill DRB failed to modify list NG-RAN.
  auto asn1_drb_failed_to_modify_list_ng_ran =
      e1ap_drb_failed_item_list_to_asn1<asn1::e1ap::drb_failed_to_modify_item_ng_ran_s>(
          item.drb_failed_to_modify_list_ng_ran);

  return asn1::e1ap::pdu_session_res_modified_item_s{
      .ng_dl_up_tnl_info_present                     = item.ng_dl_up_tnl_info.has_value(),
      .security_result_present                       = item.security_result.has_value(),
      .pdu_session_data_forwarding_info_resp_present = item.pdu_session_data_forwarding_info_resp.has_value(),
      .ie_exts_present                               = false,
      .pdu_session_id                                = to_underlying(item.pdu_session_id),
      .ng_dl_up_tnl_info                             = asn1_ng_dl_up_tnl_info,
      .security_result                               = asn1_security_result,
      .pdu_session_data_forwarding_info_resp         = asn1_data_forwarding_info_resp,
      .drb_setup_list_ng_ran                         = std::move(asn1_drb_setup_list_ng_ran),
      .drb_failed_list_ng_ran                        = std::move(asn1_drb_failed_list_ng_ran),
      .drb_modified_list_ng_ran                      = std::move(asn1_drb_modified_list_ng_ran),
      .drb_failed_to_modify_list_ng_ran              = std::move(asn1_drb_failed_to_modify_list_ng_ran),
      .ie_exts                                       = {}};
}

/// Converts an E1AP Bearer Context Modification Response to its ASN.1 representation.
inline asn1::e1ap::sys_bearer_context_mod_resp_c
e1ap_bearer_context_modification_response_to_asn1(const e1ap_bearer_context_modification_response& response)
{
  // ASN.1 choice types are only set through their set_*() methods.
  asn1::e1ap::sys_bearer_context_mod_resp_c asn1_response;
  auto& asn1_bearer_context_modification_response = asn1_response.set_ng_ran_bearer_context_mod_resp();

  // Fill PDU session resource setup mod list.
  if (!response.pdu_session_resource_setup_list.empty()) {
    asn1_bearer_context_modification_response.pdu_session_res_setup_mod_list_present = true;

    for (const auto& res_setup_mod_item : response.pdu_session_resource_setup_list) {
      asn1_bearer_context_modification_response.pdu_session_res_setup_mod_list.push_back(
          e1ap_pdu_session_res_setup_mod_item_to_asn1(res_setup_mod_item));
    }
  }

  // Fill PDU session resource failed mod list.
  if (!response.pdu_session_resource_failed_list.empty()) {
    asn1_bearer_context_modification_response.pdu_session_res_failed_mod_list_present = true;

    for (const auto& res_failed_mod_item : response.pdu_session_resource_failed_list) {
      asn1_bearer_context_modification_response.pdu_session_res_failed_mod_list.push_back(
          asn1::e1ap::pdu_session_res_failed_mod_item_s{.ie_exts_present = false,
                                                        .pdu_session_id =
                                                            to_underlying(res_failed_mod_item.pdu_session_id),
                                                        .cause   = cause_to_asn1(res_failed_mod_item.cause),
                                                        .ie_exts = {}});
    }
  }

  // Fill PDU session resource modified list.
  if (!response.pdu_session_resource_modified_list.empty()) {
    asn1_bearer_context_modification_response.pdu_session_res_modified_list_present = true;

    for (const auto& res_modified_item : response.pdu_session_resource_modified_list) {
      asn1_bearer_context_modification_response.pdu_session_res_modified_list.push_back(
          e1ap_pdu_session_res_modified_item_to_asn1(res_modified_item));
    }
  }

  // Fill PDU session resource failed to modify list.
  if (!response.pdu_session_resource_failed_to_modify_list.empty()) {
    asn1_bearer_context_modification_response.pdu_session_res_failed_to_modify_list_present = true;

    for (const auto& res_failed_to_modify_item : response.pdu_session_resource_failed_to_modify_list) {
      asn1_bearer_context_modification_response.pdu_session_res_failed_to_modify_list.push_back(
          asn1::e1ap::pdu_session_res_failed_to_modify_item_s{
              .ie_exts_present = false,
              .pdu_session_id  = to_underlying(res_failed_to_modify_item.pdu_session_id),
              .cause           = cause_to_asn1(res_failed_to_modify_item.cause),
              .ie_exts         = {}});
    }
  }

  return asn1_response;
}

} // namespace ocudu::ocuup
