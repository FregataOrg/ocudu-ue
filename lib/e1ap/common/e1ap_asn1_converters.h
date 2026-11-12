// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/slotted_vector.h"
#include "ocudu/asn1/asn1_utils.h"
#include "ocudu/asn1/e1ap/e1ap_ies.h"
#include "ocudu/e1ap/common/e1ap_types.h"
#include "ocudu/ran/cause/e1ap_cause.h"
#include "ocudu/ran/cu_types.h"
#include "ocudu/ran/nr_cgi.h"
#include "ocudu/ran/qos/qos_prio_level.h"
#include "ocudu/ran/s_nssai.h"
#include "ocudu/ran/sdap/sdap_config.h"
#include "ocudu/ran/up_transport_layer_info.h"
#include "ocudu/security/security.h"
#include "ocudu/support/enum_utils.h"
#include "ocudu/support/error_handling.h"
#include "ocudu/support/ocudu_assert.h"
#include <optional>
#include <variant>
#include <vector>

namespace ocudu {

/// Returns the value produced by \c convert if an optional IE is present, or std::nullopt otherwise.
template <typename Converter>
[[nodiscard]] inline auto make_optional_if_present(bool is_present, Converter convert)
    -> std::optional<decltype(convert())>
{
  if (!is_present) {
    return std::nullopt;
  }

  return convert();
}

/// Converts an UP transport layer info to its E1AP ASN.1 representation.
[[nodiscard]] inline asn1::e1ap::up_tnl_info_c up_tnl_info_to_asn1(const up_transport_layer_info& up_tnl_info)
{
  asn1::e1ap::up_tnl_info_c asn1_up_tnl_info;
  up_transport_layer_info_to_asn1(asn1_up_tnl_info, up_tnl_info);
  return asn1_up_tnl_info;
}

namespace details {

/// \brief Converts an optional flag to an ASN.1 enumerated type with a single \c true_value enumerator.
///
/// A \c true flag is mapped to \c true_value, a \c false flag to \c nulltype, and an absent flag to the default value.
template <typename Asn1Opts>
[[nodiscard]] inline asn1::enumerated<Asn1Opts, true> optional_flag_to_e1ap_asn1(std::optional<bool> flag)
{
  asn1::enumerated<Asn1Opts, true> asn1_flag;
  if (flag.has_value()) {
    asn1_flag.value = *flag ? Asn1Opts::options::true_value : Asn1Opts::options::nulltype;
  }
  return asn1_flag;
}

/// Converts a \c sdap_hdr_ul_cfg to the E1AP ASN.1 SDAP UL header option.
[[nodiscard]] inline asn1::e1ap::sdap_hdr_ul_opts::options sdap_hdr_ul_cfg_to_e1ap_asn1(sdap_hdr_ul_cfg hdr_cfg)
{
  if (hdr_cfg == sdap_hdr_ul_cfg::absent) {
    return asn1::e1ap::sdap_hdr_ul_opts::absent;
  }

  return asn1::e1ap::sdap_hdr_ul_opts::present;
}

/// Converts a \c sdap_hdr_dl_cfg to the E1AP ASN.1 SDAP DL header option.
[[nodiscard]] inline asn1::e1ap::sdap_hdr_dl_opts::options sdap_hdr_dl_cfg_to_e1ap_asn1(sdap_hdr_dl_cfg hdr_cfg)
{
  if (hdr_cfg == sdap_hdr_dl_cfg::absent) {
    return asn1::e1ap::sdap_hdr_dl_opts::absent;
  }

  return asn1::e1ap::sdap_hdr_dl_opts::present;
}

/// Converts an E1AP ASN.1 SDAP UL header option to a \c sdap_hdr_ul_cfg.
[[nodiscard]] inline sdap_hdr_ul_cfg
e1ap_asn1_to_sdap_hdr_ul_cfg(asn1::e1ap::sdap_hdr_ul_opts::options asn1_hdr_ul_opts)
{
  switch (asn1_hdr_ul_opts) {
    case asn1::e1ap::sdap_hdr_ul_opts::absent:
      return sdap_hdr_ul_cfg::absent;
    case asn1::e1ap::sdap_hdr_ul_opts::present:
      return sdap_hdr_ul_cfg::present;
    default:
      ocudu_assertion_failure("Invalid SDAP-Header-UL option ({})", fmt::underlying(asn1_hdr_ul_opts));
      return {};
  }
}

/// Converts an E1AP ASN.1 SDAP DL header option to a \c sdap_hdr_dl_cfg.
[[nodiscard]] inline sdap_hdr_dl_cfg
e1ap_asn1_to_sdap_hdr_dl_cfg(asn1::e1ap::sdap_hdr_dl_opts::options asn1_hdr_dl_opts)
{
  switch (asn1_hdr_dl_opts) {
    case asn1::e1ap::sdap_hdr_dl_opts::absent:
      return sdap_hdr_dl_cfg::absent;
    case asn1::e1ap::sdap_hdr_dl_opts::present:
      return sdap_hdr_dl_cfg::present;
    default:
      ocudu_assertion_failure("Invalid SDAP-Header-DL option ({})", fmt::underlying(asn1_hdr_dl_opts));
      return {};
  }
}

/// \brief Converts \c rlc_mode type to an E1AP ASN.1 type.
/// \param[in] rlc_mod rlc_mode type.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::rlc_mode_e rlc_mode_to_asn1(ocudu::pdcp_rlc_mode rlc_mod)
{
  switch (rlc_mod) {
    case ocudu::pdcp_rlc_mode::um:
      return asn1::e1ap::rlc_mode_opts::rlc_um_bidirectional;
    case ocudu::pdcp_rlc_mode::am:
      return asn1::e1ap::rlc_mode_opts::rlc_am;
    default:
      report_fatal_error("Invalid RLC mode ({})", rlc_mod);
  }
}

/// \brief Converts E1AP ASN.1 type to an \c rlc_mode type.
/// \param[in] asn1_rlc_mod E1AP ASN.1 type.
/// \return The rlc_mode object where the result of the conversion is stored.
[[nodiscard]] inline ocudu::pdcp_rlc_mode asn1_to_rlc_mode(asn1::e1ap::rlc_mode_e asn1_rlc_mod)
{
  switch (asn1_rlc_mod) {
    case asn1::e1ap::rlc_mode_opts::rlc_um_bidirectional:
    case asn1::e1ap::rlc_mode_opts::rlc_um_unidirectional_ul:
    case asn1::e1ap::rlc_mode_opts::rlc_um_unidirectional_dl:
      return ocudu::pdcp_rlc_mode::um;
    case asn1::e1ap::rlc_mode_opts::rlc_am:
      return ocudu::pdcp_rlc_mode::am;
    default:
      report_fatal_error("Invalid RLC mode: {}", asn1_rlc_mod.to_string());
  }
}

/// \brief Converts PDCP SN size from enum to E1AP ASN.1.
[[nodiscard]] inline asn1::e1ap::pdcp_sn_size_e pdcp_sn_size_to_asn1(pdcp_sn_size sn_size)
{
  switch (sn_size) {
    case pdcp_sn_size::size12bits:
      return asn1::e1ap::pdcp_sn_size_e::s_neg12;
    case pdcp_sn_size::size18bits:
      return asn1::e1ap::pdcp_sn_size_e::s_neg18;
    default:
      report_fatal_error("Unsupported PDCP SN size. PDCP SN size={}", sn_size);
  }
}

/// \brief Converts E1AP ASN.1 to PDCP SN size.
[[nodiscard]] inline pdcp_sn_size asn1_to_pdcp_sn_size(asn1::e1ap::pdcp_sn_size_e asn1_sn_size)
{
  switch (asn1_sn_size) {
    case asn1::e1ap::pdcp_sn_size_e::s_neg12:
      return pdcp_sn_size::size12bits;
    case asn1::e1ap::pdcp_sn_size_e::s_neg18:
      return pdcp_sn_size::size18bits;
    default:
      report_fatal_error("Unsupported PDCP SN size. PDCP SN size={}", fmt::underlying(asn1_sn_size.value));
  }
}

/// \brief Converts E1AP ASN.1 discard timer type to \c pdcp_discard_timer type.
[[nodiscard]] inline pdcp_discard_timer asn1_to_pdcp_discard_timer(asn1::e1ap::discard_timer_e asn1_discard_timer)
{
  switch (asn1_discard_timer) {
    case asn1::e1ap::discard_timer_opts::ms10:
      return pdcp_discard_timer::ms10;
    case asn1::e1ap::discard_timer_opts::ms20:
      return pdcp_discard_timer::ms20;
    case asn1::e1ap::discard_timer_opts::ms30:
      return pdcp_discard_timer::ms30;
    case asn1::e1ap::discard_timer_opts::ms40:
      return pdcp_discard_timer::ms40;
    case asn1::e1ap::discard_timer_opts::ms50:
      return pdcp_discard_timer::ms50;
    case asn1::e1ap::discard_timer_opts::ms60:
      return pdcp_discard_timer::ms60;
    case asn1::e1ap::discard_timer_opts::ms75:
      return pdcp_discard_timer::ms75;
    case asn1::e1ap::discard_timer_opts::ms100:
      return pdcp_discard_timer::ms100;
    case asn1::e1ap::discard_timer_opts::ms150:
      return pdcp_discard_timer::ms150;
    case asn1::e1ap::discard_timer_opts::ms200:
      return pdcp_discard_timer::ms200;
    case asn1::e1ap::discard_timer_opts::ms250:
      return pdcp_discard_timer::ms250;
    case asn1::e1ap::discard_timer_opts::ms300:
      return pdcp_discard_timer::ms300;
    case asn1::e1ap::discard_timer_opts::ms500:
      return pdcp_discard_timer::ms500;
    case asn1::e1ap::discard_timer_opts::ms750:
      return pdcp_discard_timer::ms750;
    case asn1::e1ap::discard_timer_opts::ms1500:
      return pdcp_discard_timer::ms1500;
    case asn1::e1ap::discard_timer_opts::infinity:
      return pdcp_discard_timer::infinity;
    default:
      report_fatal_error("Unsupported PDCP discard timer. PDCP discard timer={}",
                         fmt::underlying(asn1_discard_timer.value));
  }
}

/// \brief Converts \c pdcp_discard_timer type to E1AP ASN.1 discard timer type.
[[nodiscard]] inline asn1::e1ap::discard_timer_e pdcp_discard_timer_to_asn1(pdcp_discard_timer discard_timer)
{
  switch (discard_timer) {
    case pdcp_discard_timer::ms10:
      return asn1::e1ap::discard_timer_opts::ms10;
    case pdcp_discard_timer::ms20:
      return asn1::e1ap::discard_timer_opts::ms20;
    case pdcp_discard_timer::ms30:
      return asn1::e1ap::discard_timer_opts::ms30;
    case pdcp_discard_timer::ms40:
      return asn1::e1ap::discard_timer_opts::ms40;
    case pdcp_discard_timer::ms50:
      return asn1::e1ap::discard_timer_opts::ms50;
    case pdcp_discard_timer::ms60:
      return asn1::e1ap::discard_timer_opts::ms60;
    case pdcp_discard_timer::ms75:
      return asn1::e1ap::discard_timer_opts::ms75;
    case pdcp_discard_timer::ms100:
      return asn1::e1ap::discard_timer_opts::ms100;
    case pdcp_discard_timer::ms150:
      return asn1::e1ap::discard_timer_opts::ms150;
    case pdcp_discard_timer::ms200:
      return asn1::e1ap::discard_timer_opts::ms200;
    case pdcp_discard_timer::ms250:
      return asn1::e1ap::discard_timer_opts::ms250;
    case pdcp_discard_timer::ms300:
      return asn1::e1ap::discard_timer_opts::ms300;
    case pdcp_discard_timer::ms500:
      return asn1::e1ap::discard_timer_opts::ms500;
    case pdcp_discard_timer::ms750:
      return asn1::e1ap::discard_timer_opts::ms750;
    case pdcp_discard_timer::ms1500:
      return asn1::e1ap::discard_timer_opts::ms1500;
    case pdcp_discard_timer::infinity:
      return asn1::e1ap::discard_timer_opts::infinity;
    default:
      report_fatal_error("Unsupported PDCP discard timer. PDCP discard timer={}", discard_timer);
  }
}

/// \brief Converts E1AP ASN.1 t-Reordering type to \c pdcp_t_reordering type.
[[nodiscard]] inline pdcp_t_reordering asn1_to_pdcp_t_reordering(asn1::e1ap::t_reordering_e asn1_t_reordering)
{
  // t-Reordering.
  switch (asn1_t_reordering) {
    case asn1::e1ap::t_reordering_e::ms0:
      return pdcp_t_reordering::ms0;
    case asn1::e1ap::t_reordering_e::ms1:
      return pdcp_t_reordering::ms1;
    case asn1::e1ap::t_reordering_e::ms2:
      return pdcp_t_reordering::ms2;
    case asn1::e1ap::t_reordering_e::ms4:
      return pdcp_t_reordering::ms4;
    case asn1::e1ap::t_reordering_e::ms5:
      return pdcp_t_reordering::ms5;
    case asn1::e1ap::t_reordering_e::ms8:
      return pdcp_t_reordering::ms8;
    case asn1::e1ap::t_reordering_e::ms10:
      return pdcp_t_reordering::ms10;
    case asn1::e1ap::t_reordering_e::ms15:
      return pdcp_t_reordering::ms15;
    case asn1::e1ap::t_reordering_e::ms20:
      return pdcp_t_reordering::ms20;
    case asn1::e1ap::t_reordering_e::ms30:
      return pdcp_t_reordering::ms30;
    case asn1::e1ap::t_reordering_e::ms40:
      return pdcp_t_reordering::ms40;
    case asn1::e1ap::t_reordering_e::ms50:
      return pdcp_t_reordering::ms50;
    case asn1::e1ap::t_reordering_e::ms60:
      return pdcp_t_reordering::ms60;
    case asn1::e1ap::t_reordering_e::ms80:
      return pdcp_t_reordering::ms80;
    case asn1::e1ap::t_reordering_e::ms100:
      return pdcp_t_reordering::ms100;
    case asn1::e1ap::t_reordering_e::ms120:
      return pdcp_t_reordering::ms120;
    case asn1::e1ap::t_reordering_e::ms140:
      return pdcp_t_reordering::ms140;
    case asn1::e1ap::t_reordering_e::ms160:
      return pdcp_t_reordering::ms160;
    case asn1::e1ap::t_reordering_e::ms180:
      return pdcp_t_reordering::ms180;
    case asn1::e1ap::t_reordering_e::ms200:
      return pdcp_t_reordering::ms200;
    case asn1::e1ap::t_reordering_e::ms220:
      return pdcp_t_reordering::ms220;
    case asn1::e1ap::t_reordering_e::ms240:
      return pdcp_t_reordering::ms240;
    case asn1::e1ap::t_reordering_e::ms260:
      return pdcp_t_reordering::ms260;
    case asn1::e1ap::t_reordering_e::ms280:
      return pdcp_t_reordering::ms280;
    case asn1::e1ap::t_reordering_e::ms300:
      return pdcp_t_reordering::ms300;
    case asn1::e1ap::t_reordering_e::ms500:
      return pdcp_t_reordering::ms500;
    case asn1::e1ap::t_reordering_e::ms750:
      return pdcp_t_reordering::ms750;
    case asn1::e1ap::t_reordering_e::ms1000:
      return pdcp_t_reordering::ms1000;
    case asn1::e1ap::t_reordering_e::ms1250:
      return pdcp_t_reordering::ms1250;
    case asn1::e1ap::t_reordering_e::ms1500:
      return pdcp_t_reordering::ms1500;
    case asn1::e1ap::t_reordering_e::ms1750:
      return pdcp_t_reordering::ms1750;
    case asn1::e1ap::t_reordering_e::ms2000:
      return pdcp_t_reordering::ms2000;
    case asn1::e1ap::t_reordering_e::ms2250:
      return pdcp_t_reordering::ms2250;
    case asn1::e1ap::t_reordering_e::ms2500:
      return pdcp_t_reordering::ms2500;
    case asn1::e1ap::t_reordering_e::ms2750:
      return pdcp_t_reordering::ms2750;
    case asn1::e1ap::t_reordering_e::ms3000:
      return pdcp_t_reordering::ms3000;
    default:
      report_fatal_error("Unsupported PDCP t-reordering timer. PDCP t-reordering timer={}",
                         fmt::underlying(asn1_t_reordering.value));
  }
}

/// \brief Converts \c pdcp_t_reordering type to E1AP ASN.1 t-Reordering type.
[[nodiscard]] inline asn1::e1ap::t_reordering_e pdcp_t_reordering_to_asn1(pdcp_t_reordering t_reordering)
{
  switch (t_reordering) {
    case pdcp_t_reordering::ms0:
      return asn1::e1ap::t_reordering_e::ms0;
    case pdcp_t_reordering::ms1:
      return asn1::e1ap::t_reordering_e::ms1;
    case pdcp_t_reordering::ms2:
      return asn1::e1ap::t_reordering_e::ms2;
    case pdcp_t_reordering::ms4:
      return asn1::e1ap::t_reordering_e::ms4;
    case pdcp_t_reordering::ms5:
      return asn1::e1ap::t_reordering_e::ms5;
    case pdcp_t_reordering::ms8:
      return asn1::e1ap::t_reordering_e::ms8;
    case pdcp_t_reordering::ms10:
      return asn1::e1ap::t_reordering_e::ms10;
    case pdcp_t_reordering::ms15:
      return asn1::e1ap::t_reordering_e::ms15;
    case pdcp_t_reordering::ms20:
      return asn1::e1ap::t_reordering_e::ms20;
    case pdcp_t_reordering::ms30:
      return asn1::e1ap::t_reordering_e::ms30;
    case pdcp_t_reordering::ms40:
      return asn1::e1ap::t_reordering_e::ms40;
    case pdcp_t_reordering::ms50:
      return asn1::e1ap::t_reordering_e::ms50;
    case pdcp_t_reordering::ms60:
      return asn1::e1ap::t_reordering_e::ms60;
    case pdcp_t_reordering::ms80:
      return asn1::e1ap::t_reordering_e::ms80;
    case pdcp_t_reordering::ms100:
      return asn1::e1ap::t_reordering_e::ms100;
    case pdcp_t_reordering::ms120:
      return asn1::e1ap::t_reordering_e::ms120;
    case pdcp_t_reordering::ms140:
      return asn1::e1ap::t_reordering_e::ms140;
    case pdcp_t_reordering::ms160:
      return asn1::e1ap::t_reordering_e::ms160;
    case pdcp_t_reordering::ms180:
      return asn1::e1ap::t_reordering_e::ms180;
    case pdcp_t_reordering::ms200:
      return asn1::e1ap::t_reordering_e::ms200;
    case pdcp_t_reordering::ms220:
      return asn1::e1ap::t_reordering_e::ms220;
    case pdcp_t_reordering::ms240:
      return asn1::e1ap::t_reordering_e::ms240;
    case pdcp_t_reordering::ms260:
      return asn1::e1ap::t_reordering_e::ms260;
    case pdcp_t_reordering::ms280:
      return asn1::e1ap::t_reordering_e::ms280;
    case pdcp_t_reordering::ms300:
      return asn1::e1ap::t_reordering_e::ms300;
    case pdcp_t_reordering::ms500:
      return asn1::e1ap::t_reordering_e::ms500;
    case pdcp_t_reordering::ms750:
      return asn1::e1ap::t_reordering_e::ms750;
    case pdcp_t_reordering::ms1000:
      return asn1::e1ap::t_reordering_e::ms1000;
    case pdcp_t_reordering::ms1250:
      return asn1::e1ap::t_reordering_e::ms1250;
    case pdcp_t_reordering::ms1500:
      return asn1::e1ap::t_reordering_e::ms1500;
    case pdcp_t_reordering::ms1750:
      return asn1::e1ap::t_reordering_e::ms1750;
    case pdcp_t_reordering::ms2000:
      return asn1::e1ap::t_reordering_e::ms2000;
    case pdcp_t_reordering::ms2250:
      return asn1::e1ap::t_reordering_e::ms2250;
    case pdcp_t_reordering::ms2500:
      return asn1::e1ap::t_reordering_e::ms2500;
    case pdcp_t_reordering::ms2750:
      return asn1::e1ap::t_reordering_e::ms2750;
    case pdcp_t_reordering::ms3000:
      return asn1::e1ap::t_reordering_e::ms3000;
    case pdcp_t_reordering::infinity:
      return asn1::e1ap::t_reordering_e::nulltype;
    default:
      report_fatal_error("Unsupported PDCP t-reordering timer. PDCP t-reordering timer={}", t_reordering);
  }
}

/// \brief Converts E1AP ASN.1 QoS Flow Map Item to \c e1ap_qos_flow_map_item type.
[[nodiscard]] inline e1ap_qos_flow_map_item
asn1_e1ap_to_qos_flow_map_item(asn1::e1ap::qos_flow_map_item_s asn1_qos_flow_map_item)
{
  return e1ap_qos_flow_map_item{
      .qos_flow_id = uint_to_qos_flow_id(asn1_qos_flow_map_item.qos_flow_id),
      .qos_flow_map_ind =
          make_optional_if_present(asn1_qos_flow_map_item.qos_flow_map_ind_present, [&asn1_qos_flow_map_item]() {
            return static_cast<e1ap_qos_flow_map_ind>(static_cast<int>(asn1_qos_flow_map_item.qos_flow_map_ind));
          })};
}

/// \brief Converts E1AP ASN.1 QoS Characteristics to \c qos_characteristics type.
[[nodiscard]] inline qos_characteristics
e1ap_asn1_to_qos_characteristics(const asn1::e1ap::qos_characteristics_c& asn1_qos_characteristics)
{
  if (asn1_qos_characteristics.type() == asn1::e1ap::qos_characteristics_c::types_opts::dyn_5qi) {
    const auto& asn1_dyn_5qi = asn1_qos_characteristics.dyn_5qi();

    return dyn_5qi_descriptor{
        .qos_prio_level      = qos_prio_level_t{static_cast<uint8_t>(asn1_dyn_5qi.qos_prio_level)},
        .packet_delay_budget = asn1_dyn_5qi.packet_delay_budget,
        .per                 = {asn1_dyn_5qi.packet_error_rate.per_scalar, asn1_dyn_5qi.packet_error_rate.per_exponent},
        .five_qi             = make_optional_if_present(asn1_dyn_5qi.five_qi_present,
                                            [&asn1_dyn_5qi]() { return uint_to_five_qi(asn1_dyn_5qi.five_qi); }),
        .is_delay_critical   = make_optional_if_present(
            asn1_dyn_5qi.delay_crit_present,
            [&asn1_dyn_5qi]() {
              return asn1_dyn_5qi.delay_crit.value == asn1::e1ap::dyn_5qi_descriptor_s::delay_crit_opts::delay_crit;
            }),
        .averaging_win =
            make_optional_if_present(asn1_dyn_5qi.averaging_win_present,
                                     [&asn1_dyn_5qi]() { return static_cast<uint16_t>(asn1_dyn_5qi.averaging_win); }),
        .max_data_burst_volume =
            make_optional_if_present(asn1_dyn_5qi.max_data_burst_volume_present, [&asn1_dyn_5qi]() {
              return static_cast<uint16_t>(asn1_dyn_5qi.max_data_burst_volume);
            })};
  }

  const auto& asn1_non_dyn_5qi = asn1_qos_characteristics.non_dyn_5qi();

  return non_dyn_5qi_descriptor{
      .five_qi        = uint_to_five_qi(asn1_non_dyn_5qi.five_qi),
      .qos_prio_level = make_optional_if_present(
          asn1_non_dyn_5qi.qos_prio_level_present,
          [&asn1_non_dyn_5qi]() { return qos_prio_level_t{static_cast<uint8_t>(asn1_non_dyn_5qi.qos_prio_level)}; }),
      .averaging_win = make_optional_if_present(
          asn1_non_dyn_5qi.averaging_win_present,
          [&asn1_non_dyn_5qi]() { return static_cast<uint16_t>(asn1_non_dyn_5qi.averaging_win); }),
      .max_data_burst_volume =
          make_optional_if_present(asn1_non_dyn_5qi.max_data_burst_volume_present, [&asn1_non_dyn_5qi]() {
            return static_cast<uint16_t>(asn1_non_dyn_5qi.max_data_burst_volume);
          })};
}

/// \brief Converts E1AP ASN.1 Data Forwarding Request to \c e1ap_data_forwarding_request type.
[[nodiscard]] inline e1ap_data_forwarding_request
e1ap_asn1_to_data_forwarding_request(asn1::e1ap::data_forwarding_request_e asn1_data_forwarding_request)
{
  switch (asn1_data_forwarding_request) {
    case asn1::e1ap::data_forwarding_request_opts::ul:
      return e1ap_data_forwarding_request::ul;
    case asn1::e1ap::data_forwarding_request_opts::dl:
      return e1ap_data_forwarding_request::dl;
    default:
      return e1ap_data_forwarding_request::both;
  }
}

/// \brief Converts \c e1ap_data_forwarding_request type to E1AP ASN.1 Data Forwarding Request.
[[nodiscard]] inline asn1::e1ap::data_forwarding_request_e
e1ap_data_forwarding_request_to_asn1(e1ap_data_forwarding_request data_forwarding_request)
{
  switch (data_forwarding_request) {
    case e1ap_data_forwarding_request::ul:
      return asn1::e1ap::data_forwarding_request_opts::ul;
    case e1ap_data_forwarding_request::dl:
      return asn1::e1ap::data_forwarding_request_opts::dl;
    default:
      return asn1::e1ap::data_forwarding_request_opts::both;
  }
}

/// Converts an E1AP ASN.1 GBR QoS Flow Information to a \c gbr_qos_flow_information type.
[[nodiscard]] inline gbr_qos_flow_information
e1ap_asn1_to_gbr_qos_flow_information(const asn1::e1ap::gbr_qos_flow_info_s& asn1_gbr)
{
  return gbr_qos_flow_information{
      .max_br_dl = asn1_gbr.max_flow_bit_rate_dl,
      .max_br_ul = asn1_gbr.max_flow_bit_rate_ul,
      .gbr_dl    = asn1_gbr.guaranteed_flow_bit_rate_dl,
      .gbr_ul    = asn1_gbr.guaranteed_flow_bit_rate_ul,
      .max_packet_loss_rate_dl =
          make_optional_if_present(asn1_gbr.max_packet_loss_rate_dl_present,
                                   [&asn1_gbr]() { return static_cast<uint16_t>(asn1_gbr.max_packet_loss_rate_dl); }),
      .max_packet_loss_rate_ul = make_optional_if_present(asn1_gbr.max_packet_loss_rate_ul_present, [&asn1_gbr]() {
        return static_cast<uint16_t>(asn1_gbr.max_packet_loss_rate_ul);
      })};
}

/// Converts an E1AP ASN.1 QoS Flow Level QoS Parameters to a \c e1ap_qos_flow_level_qos_params type.
[[nodiscard]] inline e1ap_qos_flow_level_qos_params
e1ap_asn1_to_qos_flow_level_qos_params(const asn1::e1ap::qos_flow_level_qos_params_s& asn1_qos_params)
{
  const auto& asn1_alloc_retention = asn1_qos_params.ngran_alloc_retention_prio;

  return e1ap_qos_flow_level_qos_params{
      .qos_desc = e1ap_asn1_to_qos_characteristics(asn1_qos_params.qos_characteristics),
      .ng_ran_alloc_retention =
          alloc_and_retention_priority{.prio_level_arp = asn1_alloc_retention.prio_level,
                                       .may_trigger_preemption =
                                           asn1_alloc_retention.pre_emption_cap.value ==
                                           asn1::e1ap::pre_emption_cap_opts::may_trigger_pre_emption,
                                       .is_preemptable = asn1_alloc_retention.pre_emption_vulnerability.value ==
                                                         asn1::e1ap::pre_emption_vulnerability_opts::pre_emptable},
      .gbr_qos_flow_info        = make_optional_if_present(asn1_qos_params.gbr_qos_flow_info_present,
                                                    [&asn1_gbr = asn1_qos_params.gbr_qos_flow_info]() {
                                                      return e1ap_asn1_to_gbr_qos_flow_information(asn1_gbr);
                                                    }),
      .reflective_qos_attribute = make_optional_if_present(
          asn1_qos_params.reflective_qos_attribute_present,
          [&asn1_qos_params]() { return asn1::enum_to_bool(asn1_qos_params.reflective_qos_attribute); }),
      .add_qos_info =
          make_optional_if_present(asn1_qos_params.add_qos_info_present,
                                   [&asn1_qos_params]() { return asn1::enum_to_bool(asn1_qos_params.add_qos_info); }),
      .paging_policy_ind = make_optional_if_present(
          asn1_qos_params.paging_policy_idx_present,
          [&asn1_qos_params]() { return static_cast<uint8_t>(asn1_qos_params.paging_policy_idx); }),
      .reflective_qos_ind = make_optional_if_present(asn1_qos_params.reflective_qos_ind_present, [&asn1_qos_params]() {
        return asn1::enum_to_bool(asn1_qos_params.reflective_qos_ind);
      })};
}

} // namespace details

/// \brief Converts type \c ciphering_algorithm to an E1AP ASN.1 type.
/// \param[in] ciph_algo Ciphering Algorithm object.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::ciphering_algorithm_e
ciphering_algorithm_to_e1ap_asn1(ocudu::security::ciphering_algorithm ciph_algo)
{
  switch (ciph_algo) {
    case ocudu::security::ciphering_algorithm::nea0:
      return asn1::e1ap::ciphering_algorithm_opts::nea0;
    case ocudu::security::ciphering_algorithm::nea1:
      return asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea1;
    case ocudu::security::ciphering_algorithm::nea2:
      return asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea2;
    case ocudu::security::ciphering_algorithm::nea3:
      return asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea3;
    default:
      report_fatal_error("Invalid ciphering algorithm ({})", ciph_algo);
  }
}

/// \brief Converts E1AP ASN.1 type to \c ciphering_algorithm type.
/// \param[in] asn1_ciph_algo ASN.1 Ciphering Algorithm object.
/// \return The \c ciphering_algorithm object where the result of the conversion is stored.
[[nodiscard]] inline ocudu::security::ciphering_algorithm
e1ap_asn1_to_ciphering_algorithm(asn1::e1ap::ciphering_algorithm_e asn1_ciph_algo)
{
  switch (asn1_ciph_algo) {
    case asn1::e1ap::ciphering_algorithm_opts::nea0:
      return ocudu::security::ciphering_algorithm::nea0;
    case asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea1:
      return ocudu::security::ciphering_algorithm::nea1;
    case asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea2:
      return ocudu::security::ciphering_algorithm::nea2;
    case asn1::e1ap::ciphering_algorithm_opts::c_neg128_nea3:
      return ocudu::security::ciphering_algorithm::nea3;
    default:
      report_fatal_error("Invalid ciphering algorithm ({})", fmt::underlying(asn1_ciph_algo.value));
  }
}

/// \brief Converts type \c integrity_algorithm to an E1AP ASN.1 type.
/// \param[in] int_algo Integrity Protection Algorithm object.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::integrity_protection_algorithm_e
integrity_algorithm_to_e1ap_asn1(ocudu::security::integrity_algorithm int_algo)
{
  switch (int_algo) {
    case ocudu::security::integrity_algorithm::nia0:
      return asn1::e1ap::integrity_protection_algorithm_opts::nia0;
    case ocudu::security::integrity_algorithm::nia1:
      return asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia1;
    case ocudu::security::integrity_algorithm::nia2:
      return asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia2;
    case ocudu::security::integrity_algorithm::nia3:
      return asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia3;
    default:
      report_fatal_error("Invalid integrity protection algorithm ({})", int_algo);
  }
}

/// \brief Converts E1AP ASN.1 type to \c integrity_algorithm type.
/// \param[in] asn1_int_algo ASN.1 Integrity Protection Algorithm object.
/// \return The \c integrity_algorithm object where the result of the conversion is stored.
[[nodiscard]] inline ocudu::security::integrity_algorithm
e1ap_asn1_to_integrity_algorithm(asn1::e1ap::integrity_protection_algorithm_e asn1_int_algo)
{
  switch (asn1_int_algo) {
    case asn1::e1ap::integrity_protection_algorithm_opts::nia0:
      return ocudu::security::integrity_algorithm::nia0;
    case asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia1:
      return ocudu::security::integrity_algorithm::nia1;
    case asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia2:
      return ocudu::security::integrity_algorithm::nia2;
    case asn1::e1ap::integrity_protection_algorithm_opts::i_neg128_nia3:
      return ocudu::security::integrity_algorithm::nia3;
    default:
      report_fatal_error("Invalid integrity protection algorithm ({})", fmt::underlying(asn1_int_algo.value));
  }
}

/// \brief Converts \c s_nssai_t type to E1AP ASN.1 s-NSSAI.
/// \param[in] snssai The s-NSSAI type.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::snssai_s snssai_to_e1ap_asn1(ocudu::s_nssai_t snssai)
{
  asn1::fixed_octstring<1, true> asn1_sst;
  asn1_sst.from_number(snssai.sst.value());

  asn1::fixed_octstring<3, true> asn1_sd;
  if (snssai.sd.is_set()) {
    asn1_sd.from_number(snssai.sd.value());
  }

  return asn1::e1ap::snssai_s{
      .sd_present = snssai.sd.is_set(), .ie_exts_present = false, .sst = asn1_sst, .sd = asn1_sd, .ie_exts = {}};
}

/// \brief Converts E1AP ASN.1 s-NSSAI to \c s_nssai_t type.
/// \param[in] asn1_snssai The E1AP ASN.1 s-NSSAI.
/// \return The \c s_nssai_t type object where the result of the conversion is stored.
[[nodiscard]] inline ocudu::s_nssai_t e1ap_asn1_to_snssai(asn1::e1ap::snssai_s asn1_snssai)
{
  slice_differentiator sd;
  if (asn1_snssai.sd_present) {
    sd = slice_differentiator::create(asn1_snssai.sd.to_number()).value();
  }

  return ocudu::s_nssai_t{.sst = slice_service_type{static_cast<uint8_t>(asn1_snssai.sst.to_number())}, .sd = sd};
}

/// \brief Converts \c nr_cell_global_id_t to E1AP ASN.1.
/// \param[in] nr_cgi The common type nr cgi.
/// \return The ASN.1 nr cgi.
[[nodiscard]] inline asn1::e1ap::nr_cgi_s nr_cgi_to_e1ap_asn1(nr_cell_global_id_t nr_cgi)
{
  asn1::fixed_octstring<3, true> asn1_plmn_id;
  asn1_plmn_id = nr_cgi.plmn_id.to_bytes();

  asn1::fixed_bitstring<36, false, true> asn1_nr_cell_id;
  asn1_nr_cell_id.from_number(nr_cgi.nci.value());

  return asn1::e1ap::nr_cgi_s{
      .ie_exts_present = false, .plmn_id = asn1_plmn_id, .nr_cell_id = asn1_nr_cell_id, .ie_exts = {}};
}

/// \brief Converts type \c sdap_config to an E1AP ASN.1 type.
/// \param[in] sdap_cfg sdap config object.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::sdap_cfg_s sdap_config_to_e1ap_asn1(const sdap_config_t& sdap_cfg)
{
  return asn1::e1ap::sdap_cfg_s{.ie_exts_present = false,
                                .default_drb     = sdap_cfg.default_drb
                                                       ? asn1::e1ap::default_drb_opts::options::true_value
                                                       : asn1::e1ap::default_drb_opts::options::false_value,
                                .sdap_hdr_ul     = details::sdap_hdr_ul_cfg_to_e1ap_asn1(sdap_cfg.sdap_hdr_ul),
                                .sdap_hdr_dl     = details::sdap_hdr_dl_cfg_to_e1ap_asn1(sdap_cfg.sdap_hdr_dl),
                                .ie_exts         = {}};
}

/// \brief Converts E1AP ASN.1 type to \c sdap_config type.
/// \param[in] asn1_sdap_cfg E1AP ASN.1 config object.
/// \return The \c sdap_config object where the result of the conversion is stored.
[[nodiscard]] inline sdap_config_t e1ap_asn1_to_sdap_config(asn1::e1ap::sdap_cfg_s asn1_sdap_cfg)
{
  return sdap_config_t{.pdu_session = pdu_session_id_t::invalid,
                       .sdap_hdr_dl = details::e1ap_asn1_to_sdap_hdr_dl_cfg(asn1_sdap_cfg.sdap_hdr_dl),
                       .sdap_hdr_ul = details::e1ap_asn1_to_sdap_hdr_ul_cfg(asn1_sdap_cfg.sdap_hdr_ul),
                       .default_drb = asn1_sdap_cfg.default_drb == asn1::e1ap::default_drb_opts::options::true_value,
                       .mapped_qos_flows_to_add     = {},
                       .mapped_qos_flows_to_release = {}};
}

/// \brief Converts type \c e1ap_pdcp_config to an E1AP ASN.1 type.
/// \param[in] pdcp_cfg pdcp config object.
/// \return The E1AP ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::pdcp_cfg_s pdcp_config_to_e1ap_asn1(const e1ap_pdcp_config& pdcp_cfg)
{
  // ASN.1 choice types are only set through their set_*() methods.
  auto create_rohc_params = [](std::optional<e1ap_rohc_config> rohc_config) {
    asn1::e1ap::rohc_params_c asn1_rohc_params;
    if (!rohc_config.has_value()) {
      return asn1_rohc_params;
    }

    const e1ap_rohc_params& rohc_params = rohc_config->rohc_params;

    switch (rohc_config->rohc_type) {
      case e1ap_rohc_type::rohc: {
        auto& e1ap_rohc         = asn1_rohc_params.set_rohc();
        e1ap_rohc.max_c_id      = rohc_params.max_cid;
        e1ap_rohc.rohc_profiles = rohc_params.rohc_profiles;
        if (rohc_params.continue_rohc) {
          e1ap_rohc.continue_rohc_present = true;
          e1ap_rohc.continue_rohc         = asn1::e1ap::rohc_s::continue_rohc_opts::options::true_value;
        }
      } break;
      case e1ap_rohc_type::uplink_only_rohc: {
        auto& e1ap_rohc         = asn1_rohc_params.set_ul_only_rohc();
        e1ap_rohc.max_c_id      = rohc_params.max_cid;
        e1ap_rohc.rohc_profiles = rohc_params.rohc_profiles;
        if (rohc_params.continue_rohc) {
          e1ap_rohc.continue_rohc_present = true;
          e1ap_rohc.continue_rohc         = asn1::e1ap::ul_only_rohc_s::continue_rohc_opts::options::true_value;
        }
      } break;
    }
    return asn1_rohc_params;
  };

  auto create_ul_data_split_thres = [](std::optional<int32_t> ul_data_split_thres) {
    asn1::e1ap::ul_data_split_thres_e asn1_ul_data_split_thres;
    if (ul_data_split_thres.has_value()) {
      asn1::number_to_enum(asn1_ul_data_split_thres, *ul_data_split_thres);
    }
    return asn1_ul_data_split_thres;
  };

  auto create_t_reordering_timer = [](std::optional<pdcp_t_reordering> t_reordering_timer) {
    if (!t_reordering_timer.has_value()) {
      return asn1::e1ap::t_reordering_timer_s{
          .ie_exts_present = false, .t_reordering = asn1::e1ap::t_reordering_e{}, .ie_exts = {}};
    }

    return asn1::e1ap::t_reordering_timer_s{.ie_exts_present = false,
                                            .t_reordering    = details::pdcp_t_reordering_to_asn1(*t_reordering_timer),
                                            .ie_exts         = {}};
  };

  auto create_discard_timer = [](std::optional<pdcp_discard_timer> discard_timer) {
    if (!discard_timer.has_value()) {
      return asn1::e1ap::discard_timer_e{};
    }

    return details::pdcp_discard_timer_to_asn1(*discard_timer);
  };

  auto create_dupl_activation = [](std::optional<e1ap_dupl_activation> dupl_activation) {
    if (!dupl_activation.has_value()) {
      return asn1::e1ap::dupl_activation_e{};
    }

    return asn1::e1ap::dupl_activation_e{
        static_cast<asn1::e1ap::dupl_activation_opts::options>(static_cast<int>(*dupl_activation))};
  };

  return asn1::e1ap::pdcp_cfg_s{
      .rohc_params_present           = pdcp_cfg.rohc_config.has_value(),
      .t_reordering_timer_present    = pdcp_cfg.t_reordering_timer.has_value(),
      .discard_timer_present         = pdcp_cfg.discard_timer.has_value(),
      .ul_data_split_thres_present   = pdcp_cfg.ul_data_split_thres.has_value(),
      .pdcp_dupl_present             = pdcp_cfg.pdcp_dupl.has_value(),
      .pdcp_reest_present            = pdcp_cfg.pdcp_reest.has_value(),
      .pdcp_data_recovery_present    = pdcp_cfg.pdcp_data_recovery.has_value(),
      .dupl_activation_present       = pdcp_cfg.dupl_activation.has_value(),
      .out_of_order_delivery_present = pdcp_cfg.out_of_order_delivery.has_value(),
      .ie_exts_present               = false,
      .pdcp_sn_size_ul               = details::pdcp_sn_size_to_asn1(pdcp_cfg.pdcp_sn_size_ul),
      .pdcp_sn_size_dl               = details::pdcp_sn_size_to_asn1(pdcp_cfg.pdcp_sn_size_dl),
      .rlc_mode                      = details::rlc_mode_to_asn1(pdcp_cfg.rlc_mod),
      .rohc_params                   = create_rohc_params(pdcp_cfg.rohc_config),
      .t_reordering_timer            = create_t_reordering_timer(pdcp_cfg.t_reordering_timer),
      .discard_timer                 = create_discard_timer(pdcp_cfg.discard_timer),
      .ul_data_split_thres           = create_ul_data_split_thres(pdcp_cfg.ul_data_split_thres),
      .pdcp_dupl  = details::optional_flag_to_e1ap_asn1<asn1::e1ap::pdcp_dupl_opts>(pdcp_cfg.pdcp_dupl),
      .pdcp_reest = details::optional_flag_to_e1ap_asn1<asn1::e1ap::pdcp_reest_opts>(pdcp_cfg.pdcp_reest),
      .pdcp_data_recovery =
          details::optional_flag_to_e1ap_asn1<asn1::e1ap::pdcp_data_recovery_opts>(pdcp_cfg.pdcp_data_recovery),
      .dupl_activation = create_dupl_activation(pdcp_cfg.dupl_activation),
      .out_of_order_delivery =
          details::optional_flag_to_e1ap_asn1<asn1::e1ap::out_of_order_delivery_opts>(pdcp_cfg.out_of_order_delivery),
      .ie_exts = {}};
}

/// \brief Converts E1AP ASN.1 type to an \c e1ap_pdcp_config type.
/// \param[in] asn1_pdcp_cfg E1AP ASN.1 object.
/// \return The pdcp config object where the result of the conversion is stored.
[[nodiscard]] inline e1ap_pdcp_config e1ap_asn1_to_pdcp_config(const asn1::e1ap::pdcp_cfg_s& asn1_pdcp_cfg)
{
  auto create_rohc_config = [&asn1_rohc_params = asn1_pdcp_cfg.rohc_params]() {
    switch (asn1_rohc_params.type().value) {
      case asn1::e1ap::rohc_params_c::types_opts::rohc: {
        const auto& asn1_rohc = asn1_rohc_params.rohc();
        return e1ap_rohc_config{
            .rohc_type   = e1ap_rohc_type::rohc,
            .rohc_params = e1ap_rohc_params{
                .max_cid       = asn1_rohc.max_c_id,
                .rohc_profiles = asn1_rohc.rohc_profiles,
                .continue_rohc = make_optional_if_present(asn1_rohc.continue_rohc_present, [&asn1_rohc]() {
                  return asn1_rohc.continue_rohc == asn1::e1ap::rohc_s::continue_rohc_opts::options::true_value;
                })}};
      }
      case asn1::e1ap::rohc_params_c::types_opts::ul_only_rohc: {
        const auto& asn1_rohc = asn1_rohc_params.ul_only_rohc();
        return e1ap_rohc_config{
            .rohc_type   = e1ap_rohc_type::uplink_only_rohc,
            .rohc_params = e1ap_rohc_params{
                .max_cid       = asn1_rohc.max_c_id,
                .rohc_profiles = asn1_rohc.rohc_profiles,
                .continue_rohc = make_optional_if_present(asn1_rohc.continue_rohc_present, [&asn1_rohc]() {
                  return asn1_rohc.continue_rohc == asn1::e1ap::ul_only_rohc_s::continue_rohc_opts::options::true_value;
                })}};
      }
      default:
        report_fatal_error("Cannot convert E1AP ASN.1 ROHC type {} to common type",
                           fmt::underlying(asn1_rohc_params.type().value));
    }
  };

  return e1ap_pdcp_config{
      .pdcp_sn_size_ul    = details::asn1_to_pdcp_sn_size(asn1_pdcp_cfg.pdcp_sn_size_ul),
      .pdcp_sn_size_dl    = details::asn1_to_pdcp_sn_size(asn1_pdcp_cfg.pdcp_sn_size_dl),
      .rlc_mod            = details::asn1_to_rlc_mode(asn1_pdcp_cfg.rlc_mode),
      .rohc_config        = make_optional_if_present(asn1_pdcp_cfg.rohc_params_present, create_rohc_config),
      .t_reordering_timer = make_optional_if_present(asn1_pdcp_cfg.t_reordering_timer_present,
                                                     [&asn1_pdcp_cfg]() {
                                                       return details::asn1_to_pdcp_t_reordering(
                                                           asn1_pdcp_cfg.t_reordering_timer.t_reordering);
                                                     }),
      .discard_timer      = make_optional_if_present(
          asn1_pdcp_cfg.discard_timer_present,
          [&asn1_pdcp_cfg]() { return details::asn1_to_pdcp_discard_timer(asn1_pdcp_cfg.discard_timer); }),
      .ul_data_split_thres =
          make_optional_if_present(asn1_pdcp_cfg.ul_data_split_thres_present,
                                   [&asn1_pdcp_cfg]() { return asn1_pdcp_cfg.ul_data_split_thres.to_number(); }),
      .pdcp_dupl = make_optional_if_present(
          asn1_pdcp_cfg.pdcp_dupl_present,
          [&asn1_pdcp_cfg]() { return asn1_pdcp_cfg.pdcp_dupl == asn1::e1ap::pdcp_dupl_opts::options::true_value; }),
      .pdcp_reest = make_optional_if_present(
          asn1_pdcp_cfg.pdcp_reest_present,
          [&asn1_pdcp_cfg]() { return asn1_pdcp_cfg.pdcp_reest == asn1::e1ap::pdcp_reest_opts::options::true_value; }),
      .pdcp_data_recovery = make_optional_if_present(asn1_pdcp_cfg.pdcp_data_recovery_present,
                                                     [&asn1_pdcp_cfg]() {
                                                       return asn1_pdcp_cfg.pdcp_data_recovery ==
                                                              asn1::e1ap::pdcp_data_recovery_opts::options::true_value;
                                                     }),
      .dupl_activation    = make_optional_if_present(asn1_pdcp_cfg.dupl_activation_present,
                                                  [&asn1_pdcp_cfg]() {
                                                    return static_cast<e1ap_dupl_activation>(
                                                        static_cast<int>(asn1_pdcp_cfg.dupl_activation));
                                                  }),
      .out_of_order_delivery =
          make_optional_if_present(asn1_pdcp_cfg.out_of_order_delivery_present, [&asn1_pdcp_cfg]() {
            return asn1_pdcp_cfg.out_of_order_delivery == asn1::e1ap::out_of_order_delivery_opts::options::true_value;
          })};
}

/// \brief Converts E1AP Cause to \c e1ap_cause_t type.
/// \param[in] e1ap_cause The E1AP Cause.
/// \return The cause type.
[[nodiscard]] inline e1ap_cause_t asn1_to_cause(const asn1::e1ap::cause_c& e1ap_cause)
{
  switch (e1ap_cause.type()) {
    case asn1::e1ap::cause_c::types_opts::radio_network:
      return static_cast<e1ap_cause_radio_network_t>(e1ap_cause.radio_network().value);
    case asn1::e1ap::cause_c::types_opts::transport:
      return static_cast<e1ap_cause_transport_t>(e1ap_cause.transport().value);
    case asn1::e1ap::cause_c::types_opts::protocol:
      return static_cast<cause_protocol_t>(e1ap_cause.protocol().value);
    case asn1::e1ap::cause_c::types_opts::misc:
      return static_cast<cause_misc_t>(e1ap_cause.misc().value);
    default:
      // The ASN.1 defines no Cause extension. Use the unspecified cause for an unknown extension.
      return cause_misc_t::unspecified;
  }
}

/// \brief Converts \c e1ap_cause_t type to E1AP ASN.1 cause.
/// \param[in] cause The e1ap_cause_t type.
/// \return The E1AP ASN.1 cause.
[[nodiscard]] inline asn1::e1ap::cause_c cause_to_asn1(e1ap_cause_t cause)
{
  asn1::e1ap::cause_c asn1_cause;

  if (const auto* result = std::get_if<e1ap_cause_radio_network_t>(&cause)) {
    asn1_cause.set_radio_network() = static_cast<asn1::e1ap::cause_radio_network_opts::options>(*result);
    return asn1_cause;
  }
  if (const auto* result = std::get_if<e1ap_cause_transport_t>(&cause)) {
    asn1_cause.set_transport() = static_cast<asn1::e1ap::cause_transport_opts::options>(*result);
    return asn1_cause;
  }
  if (const auto* result = std::get_if<cause_protocol_t>(&cause)) {
    asn1_cause.set_protocol() = static_cast<asn1::e1ap::cause_protocol_opts::options>(*result);
    return asn1_cause;
  }
  if (const auto* result = std::get_if<cause_misc_t>(&cause)) {
    asn1_cause.set_misc() = static_cast<asn1::e1ap::cause_misc_opts::options>(*result);
    return asn1_cause;
  }

  report_fatal_error("Cannot convert cause to E1AP type: {}", cause);
  return asn1_cause;
}

/// \brief Converts E1AP NG DL UP Unchanged to its boolean representation.
/// \param[in] ng_dl_up_unchanged The E1AP NG DL UP Unchanged.
/// \return The boolean representation of E1AP NG DL UP Unchanged.
[[nodiscard]] inline bool
e1ap_asn1_ng_dl_up_unchanged_to_bool(asn1::e1ap::pdu_session_res_setup_item_s::ng_dl_up_unchanged_e_ ng_dl_up_unchanged)
{
  return ng_dl_up_unchanged.value ==
         asn1::e1ap::pdu_session_res_setup_item_s::ng_dl_up_unchanged_opts::options::true_value;
}

/// \brief Converts E1AP ASN.1 PDCP Count to \c e1ap_pdcp_count type.
[[nodiscard]] inline e1ap_pdcp_count e1ap_asn1_pdcp_count_to_pdcp_count(asn1::e1ap::pdcp_count_s asn1_pdcp_count)
{
  return e1ap_pdcp_count{.pdcp_sn = asn1_pdcp_count.pdcp_sn, .hfn = asn1_pdcp_count.hfn};
}

/// \brief Converts E1AP ASN.1 CGI to \c nr_cell_global_id_t type.
[[nodiscard]] inline nr_cell_global_id_t e1ap_asn1_to_cgi(const asn1::e1ap::nr_cgi_s& asn1_cgi)
{
  return nr_cell_global_id_t{plmn_identity::from_bytes(asn1_cgi.plmn_id.to_bytes()).value(),
                             nr_cell_identity::create(asn1_cgi.nr_cell_id.to_number()).value()};
}

/// \brief Converts E1AP ASN.1 Cell Group Info to \c std::vector<e1ap_cell_group_info_item> type.
[[nodiscard]] inline std::vector<e1ap_cell_group_info_item>
e1ap_asn1_to_cell_group_info(const asn1::e1ap::cell_group_info_l& asn1_cell_group_info)
{
  std::vector<e1ap_cell_group_info_item> cell_group_info;

  for (const auto& asn1_cell_group_info_item : asn1_cell_group_info) {
    cell_group_info.push_back(e1ap_cell_group_info_item{
        .cell_group_id = asn1_cell_group_info_item.cell_group_id,
        .ul_cfg        = make_optional_if_present(asn1_cell_group_info_item.ul_cfg_present,
                                           [&asn1_cell_group_info_item]() {
                                             return static_cast<e1ap_ul_cfg>(
                                                 static_cast<int>(asn1_cell_group_info_item.ul_cfg));
                                           }),
        .dl_tx_stop    = make_optional_if_present(asn1_cell_group_info_item.dl_tx_stop_present,
                                               [&asn1_cell_group_info_item]() {
                                                 return static_cast<e1ap_dl_tx_stop>(
                                                     static_cast<int>(asn1_cell_group_info_item.dl_tx_stop));
                                               }),
        .rat_type =
            make_optional_if_present(asn1_cell_group_info_item.rat_type_present, [&asn1_cell_group_info_item]() {
              return static_cast<e1ap_rat_type>(static_cast<int>(asn1_cell_group_info_item.rat_type));
            })});
  }

  return cell_group_info;
}

/// \brief Converts E1AP ASN.1 QoS Flow Map Info to \c slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item>
/// type.
[[nodiscard]] inline slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item>
e1ap_asn1_to_flow_map_info(const asn1::e1ap::qos_flow_qos_param_list_l& asn1_flow_map_list)
{
  slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_qos_param_item> flow_map_info;

  for (const auto& asn1_flow_map_item : asn1_flow_map_list) {
    flow_map_info.emplace(
        uint_to_qos_flow_id(asn1_flow_map_item.qos_flow_id),
        e1ap_qos_flow_qos_param_item{
            .qos_flow_id = uint_to_qos_flow_id(asn1_flow_map_item.qos_flow_id),
            .qos_flow_level_qos_params =
                details::e1ap_asn1_to_qos_flow_level_qos_params(asn1_flow_map_item.qos_flow_level_qos_params),
            .qos_flow_map_ind =
                make_optional_if_present(asn1_flow_map_item.qos_flow_map_ind_present, [&asn1_flow_map_item]() {
                  return static_cast<e1ap_qos_flow_map_ind>(static_cast<int>(asn1_flow_map_item.qos_flow_map_ind));
                })});
  }

  return flow_map_info;
}

/// \brief Converts E1AP ASN.1 Data Forwarding Info Request to \c e1ap_data_forwarding_info_request type.
[[nodiscard]] inline e1ap_data_forwarding_info_request e1ap_asn1_to_data_forwarding_info_request(
    const asn1::e1ap::data_forwarding_info_request_s& asn1_data_forwarding_info_request)
{
  auto create_qos_flows_forwarded_on_fwd_tunnels = [](const auto& asn1_qos_flows_forwarded_list) {
    slotted_id_vector<qos_flow_id_t, e1ap_qos_flow_map_item> qos_flows_forwarded_on_fwd_tunnels;
    for (const auto& asn1_qos_flows_forwarded_item : asn1_qos_flows_forwarded_list) {
      qos_flows_forwarded_on_fwd_tunnels.emplace(
          uint_to_qos_flow_id(asn1_qos_flows_forwarded_item.qos_flow_id),
          details::asn1_e1ap_to_qos_flow_map_item(asn1_qos_flows_forwarded_item));
    }
    return qos_flows_forwarded_on_fwd_tunnels;
  };

  return e1ap_data_forwarding_info_request{
      .data_forwarding_request =
          details::e1ap_asn1_to_data_forwarding_request(asn1_data_forwarding_info_request.data_forwarding_request),
      .qos_flows_forwarded_on_fwd_tunnels = create_qos_flows_forwarded_on_fwd_tunnels(
          asn1_data_forwarding_info_request.qos_flows_forwarded_on_fwd_tunnels)};
}

/// \brief Converts \c e1ap_data_forwarding_info_request type to E1AP ASN.1 Data Forwarding Info Request.
[[nodiscard]] inline asn1::e1ap::data_forwarding_info_request_s
e1ap_data_forwarding_info_request_to_asn1(const e1ap_data_forwarding_info_request& data_forwarding_info_request)
{
  auto create_qos_flows_forwarded_on_fwd_tunnels = [](const auto& qos_flows_forwarded_on_fwd_tunnels) {
    asn1::e1ap::qos_flow_map_list_l asn1_qos_flows_forwarded_on_fwd_tunnels;
    for (const auto& qos_flow_map_item : qos_flows_forwarded_on_fwd_tunnels) {
      // Enumerated wrappers can only be set through their enumerators.
      asn1::e1ap::qos_flow_map_ind_e asn1_qos_flow_map_ind;
      if (qos_flow_map_item.qos_flow_map_ind.has_value()) {
        asn1_qos_flow_map_ind = static_cast<asn1::e1ap::qos_flow_map_ind_opts::options>(
            static_cast<int>(*qos_flow_map_item.qos_flow_map_ind));
      }

      asn1_qos_flows_forwarded_on_fwd_tunnels.push_back(
          asn1::e1ap::qos_flow_map_item_s{.qos_flow_map_ind_present = qos_flow_map_item.qos_flow_map_ind.has_value(),
                                          .ie_exts_present          = false,
                                          .qos_flow_id              = to_underlying(qos_flow_map_item.qos_flow_id),
                                          .qos_flow_map_ind         = asn1_qos_flow_map_ind,
                                          .ie_exts                  = {}});
    }
    return asn1_qos_flows_forwarded_on_fwd_tunnels;
  };

  return asn1::e1ap::data_forwarding_info_request_s{
      .ie_exts_present = false,
      .data_forwarding_request =
          details::e1ap_data_forwarding_request_to_asn1(data_forwarding_info_request.data_forwarding_request),
      .qos_flows_forwarded_on_fwd_tunnels =
          create_qos_flows_forwarded_on_fwd_tunnels(data_forwarding_info_request.qos_flows_forwarded_on_fwd_tunnels),
      .ie_exts = {}};
}

/// \brief Converts E1AP ASN.1 Data Forwarding Information to \c e1ap_data_forwarding_info type.
[[nodiscard]] inline e1ap_data_forwarding_info
e1ap_asn1_to_data_forwarding_info(const asn1::e1ap::data_forwarding_info_s& asn1_data_forwarding_info)
{
  auto create_data_forwarding_to_ng_ran_qos_flow_info_list = [&asn1_ie_exts = asn1_data_forwarding_info.ie_exts]() {
    std::vector<qos_flow_id_t> data_forwarding_to_ng_ran_qos_flow_info_list;
    if (asn1_ie_exts.data_forwardingto_ng_ran_qos_flow_info_list_present) {
      for (const auto& asn1_qos_flow : asn1_ie_exts.data_forwardingto_ng_ran_qos_flow_info_list) {
        data_forwarding_to_ng_ran_qos_flow_info_list.push_back(uint_to_qos_flow_id(asn1_qos_flow.qos_flow_id));
      }
    }
    return data_forwarding_to_ng_ran_qos_flow_info_list;
  };

  return e1ap_data_forwarding_info{
      .ul_data_forwarding = make_optional_if_present(asn1_data_forwarding_info.ul_data_forwarding_present,
                                                     [&asn1_data_forwarding_info]() {
                                                       return asn1_to_up_transport_layer_info(
                                                           asn1_data_forwarding_info.ul_data_forwarding);
                                                     }),
      .dl_data_forwarding = make_optional_if_present(asn1_data_forwarding_info.dl_data_forwarding_present,
                                                     [&asn1_data_forwarding_info]() {
                                                       return asn1_to_up_transport_layer_info(
                                                           asn1_data_forwarding_info.dl_data_forwarding);
                                                     }),
      .data_forwarding_to_ng_ran_qos_flow_info_list = create_data_forwarding_to_ng_ran_qos_flow_info_list()};
}

/// \brief Converts \c e1ap_data_forwarding_info type to E1AP ASN.1 Data Forwarding Information.
[[nodiscard]] inline asn1::e1ap::data_forwarding_info_s
e1ap_data_forwarding_info_to_asn1(const e1ap_data_forwarding_info& data_forwarding_info)
{
  auto create_qos_flow_info_list = [](const std::vector<qos_flow_id_t>& qos_flow_ids) {
    asn1::e1ap::data_forwardingto_ng_ran_qos_flow_info_list_l asn1_qos_flow_info_list;
    for (qos_flow_id_t qos_flow_id : qos_flow_ids) {
      asn1_qos_flow_info_list.push_back(asn1::e1ap::data_forwardingto_ng_ran_qos_flow_info_list_item_s{
          .ie_exts_present = false, .qos_flow_id = to_underlying(qos_flow_id), .ie_exts = {}});
    }
    return asn1_qos_flow_info_list;
  };

  auto create_up_tnl_info = [](const std::optional<up_transport_layer_info>& up_tnl_info) {
    if (!up_tnl_info.has_value()) {
      return asn1::e1ap::up_tnl_info_c{};
    }

    return up_tnl_info_to_asn1(*up_tnl_info);
  };

  bool has_qos_flow_info_list = !data_forwarding_info.data_forwarding_to_ng_ran_qos_flow_info_list.empty();

  return asn1::e1ap::data_forwarding_info_s{
      .ul_data_forwarding_present = data_forwarding_info.ul_data_forwarding.has_value(),
      .dl_data_forwarding_present = data_forwarding_info.dl_data_forwarding.has_value(),
      .ie_exts_present            = has_qos_flow_info_list,
      .ul_data_forwarding         = create_up_tnl_info(data_forwarding_info.ul_data_forwarding),
      .dl_data_forwarding         = create_up_tnl_info(data_forwarding_info.dl_data_forwarding),
      .ie_exts                    = asn1::e1ap::data_forwarding_info_ext_ies_container{
                             .data_forwardingto_ng_ran_qos_flow_info_list_present = has_qos_flow_info_list,
                             .pdu_setbased_handling_ind_present                   = false,
                             .data_forwardingto_ng_ran_qos_flow_info_list =
              create_qos_flow_info_list(data_forwarding_info.data_forwarding_to_ng_ran_qos_flow_info_list),
                             .pdu_setbased_handling_ind = asn1::e1ap::pdu_setbased_handling_ind_e{}}};
}

/// \brief Converts E1AP ASN.1 PDCP SN Status Info to \c e1ap_pdcp_sn_status_info type.
[[nodiscard]] inline e1ap_pdcp_sn_status_info
e1ap_asn1_to_pdcp_sn_status_info(const asn1::e1ap::pdcp_sn_status_info_s& asn1_pdcp_sn_status_info)
{
  const auto& asn1_status_transfer_ul = asn1_pdcp_sn_status_info.pdcp_status_transfer_ul;
  const auto& asn1_status_transfer_dl = asn1_pdcp_sn_status_info.pdcp_status_transfer_dl;

  return e1ap_pdcp_sn_status_info{
      .pdcp_status_transfer_ul =
          e1ap_drb_status_transfer{
              .count_value                = e1ap_pdcp_count{.pdcp_sn = asn1_status_transfer_ul.count_value.pdcp_sn,
                                                            .hfn     = asn1_status_transfer_ul.count_value.hfn},
              .receive_status_of_pdcp_sdu = make_optional_if_present(
                  asn1_status_transfer_ul.receive_statusof_pdcp_sdu_present,
                  [&asn1_status_transfer_ul]() {
                    return static_cast<uint64_t>(asn1_status_transfer_ul.receive_statusof_pdcp_sdu.to_number());
                  })},
      .pdcp_status_transfer_dl =
          e1ap_pdcp_count{.pdcp_sn = asn1_status_transfer_dl.pdcp_sn, .hfn = asn1_status_transfer_dl.hfn}};
}

/// \brief Converts a list of E1AP DRB setup items to an ASN.1 list of type \c template_asn1_item.
template <typename template_asn1_item>
[[nodiscard]] inline asn1::dyn_array<template_asn1_item>
e1ap_drb_item_list_to_asn1(const slotted_id_vector<drb_id_t, e1ap_drb_setup_item_ng_ran>& drb_setup_list_ng_ran)
{
  auto create_ul_up_transport_params = [](const std::vector<e1ap_up_params_item>& ul_up_transport_params) {
    asn1::e1ap::up_params_l asn1_ul_up_transport_params;
    for (const auto& ul_up_transport_param : ul_up_transport_params) {
      asn1_ul_up_transport_params.push_back(
          asn1::e1ap::up_params_item_s{.ie_exts_present = false,
                                       .up_tnl_info     = up_tnl_info_to_asn1(ul_up_transport_param.up_tnl_info),
                                       .cell_group_id   = 0,
                                       .ie_exts         = {}});
    }
    return asn1_ul_up_transport_params;
  };

  auto create_flow_setup_list = [](const auto& flow_setup_list) {
    asn1::e1ap::qos_flow_list_l asn1_flow_setup_list;
    for (const auto& qos_flow_item : flow_setup_list) {
      asn1_flow_setup_list.push_back(asn1::e1ap::qos_flow_item_s{
          .ie_exts_present = false, .qos_flow_id = to_underlying(qos_flow_item.qos_flow_id), .ie_exts = {}});
    }
    return asn1_flow_setup_list;
  };

  auto create_flow_failed_list = [](const auto& flow_failed_list) {
    asn1::e1ap::qos_flow_failed_list_l asn1_flow_failed_list;
    for (const auto& flow_failed_item : flow_failed_list) {
      asn1_flow_failed_list.push_back(
          asn1::e1ap::qos_flow_failed_item_s{.ie_exts_present = false,
                                             .qos_flow_id     = to_underlying(flow_failed_item.qos_flow_id),
                                             .cause           = asn1::e1ap::cause_c{},
                                             .ie_exts         = {}});
    }
    return asn1_flow_failed_list;
  };

  auto create_drb_data_forwarding_info_resp = [](const std::optional<e1ap_data_forwarding_info>& info) {
    if (!info.has_value()) {
      return asn1::e1ap::data_forwarding_info_s{
          .ul_data_forwarding_present = false,
          .dl_data_forwarding_present = false,
          .ie_exts_present            = false,
          .ul_data_forwarding         = asn1::e1ap::up_tnl_info_c{},
          .dl_data_forwarding         = asn1::e1ap::up_tnl_info_c{},
          .ie_exts                    = asn1::e1ap::data_forwarding_info_ext_ies_container{
                                 .data_forwardingto_ng_ran_qos_flow_info_list_present = false,
                                 .pdu_setbased_handling_ind_present                   = false,
                                 .data_forwardingto_ng_ran_qos_flow_info_list =
                  asn1::e1ap::data_forwardingto_ng_ran_qos_flow_info_list_l{},
                                 .pdu_setbased_handling_ind = asn1::e1ap::pdu_setbased_handling_ind_e{}}};
    }

    return e1ap_data_forwarding_info_to_asn1(*info);
  };

  asn1::dyn_array<template_asn1_item> asn1_drb_item_list;

  for (const auto& drb_setup_item_ng_ran : drb_setup_list_ng_ran) {
    asn1_drb_item_list.push_back(template_asn1_item{
        .drb_data_forwarding_info_resp_present = drb_setup_item_ng_ran.drb_data_forwarding_info_resp.has_value(),
        .ie_exts_present                       = false,
        .drb_id                                = to_underlying(drb_setup_item_ng_ran.drb_id),
        .drb_data_forwarding_info_resp =
            create_drb_data_forwarding_info_resp(drb_setup_item_ng_ran.drb_data_forwarding_info_resp),
        .ul_up_transport_params = create_ul_up_transport_params(drb_setup_item_ng_ran.ul_up_transport_params),
        .flow_setup_list        = create_flow_setup_list(drb_setup_item_ng_ran.flow_setup_list),
        .flow_failed_list       = create_flow_failed_list(drb_setup_item_ng_ran.flow_failed_list),
        .ie_exts                = {}});
  }

  return asn1_drb_item_list;
}

/// \brief Converts a list of E1AP DRB failed items to an ASN.1 list of type \c template_asn1_item.
template <typename template_asn1_item>
[[nodiscard]] inline asn1::dyn_array<template_asn1_item> e1ap_drb_failed_item_list_to_asn1(
    const slotted_id_vector<drb_id_t, e1ap_drb_failed_item_ng_ran>& drb_failed_list_ng_ran)
{
  asn1::dyn_array<template_asn1_item> asn1_drb_item_list;

  for (const auto& drb_failed_item : drb_failed_list_ng_ran) {
    asn1_drb_item_list.push_back(template_asn1_item{.ie_exts_present = false,
                                                    .drb_id          = to_underlying(drb_failed_item.drb_id),
                                                    .cause           = cause_to_asn1(drb_failed_item.cause),
                                                    .ie_exts         = {}});
  }

  return asn1_drb_item_list;
}

/// \brief Converts ASN.1 activity notification level to \c activity_notification_level_t.
/// \return The activity notification level, or \c activity_notification_level_t::invalid for an unknown value.
[[nodiscard]] inline activity_notification_level_t
asn1_to_activity_notification_level(asn1::e1ap::activity_notif_level_e asn1_activity_notification)
{
  switch (asn1_activity_notification.value) {
    case asn1::e1ap::activity_notif_level_opts::options::drb:
      return activity_notification_level_t::drb;
    case asn1::e1ap::activity_notif_level_opts::options::pdu_session:
      return activity_notification_level_t::pdu_session;
    case asn1::e1ap::activity_notif_level_opts::options::ue:
      return activity_notification_level_t::ue;
    default:
      return activity_notification_level_t::invalid;
  }
}

/// \brief Converts type \c security_result_t to an ASN.1 type.
/// \param[in] security_result Security Result IE contents.
/// \return The ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::security_result_s security_result_to_asn1(security_result_t security_result)
{
  auto create_integrity_protection_result =
      [](integrity_protection_result_t result) -> asn1::e1ap::integrity_protection_result_e {
    switch (result) {
      case integrity_protection_result_t::performed:
        return asn1::e1ap::integrity_protection_result_opts::performed;
      case integrity_protection_result_t::not_performed:
        return asn1::e1ap::integrity_protection_result_opts::not_performed;
      default:
        report_fatal_error("Cannot convert security result to E1AP type");
    }
  };

  auto create_confidentiality_protection_result =
      [](confidentiality_protection_result_t result) -> asn1::e1ap::confidentiality_protection_result_e {
    switch (result) {
      case confidentiality_protection_result_t::performed:
        return asn1::e1ap::confidentiality_protection_result_opts::performed;
      case confidentiality_protection_result_t::not_performed:
        return asn1::e1ap::confidentiality_protection_result_opts::not_performed;
      default:
        report_fatal_error("Cannot convert security result to E1AP type");
    }
  };

  return asn1::e1ap::security_result_s{
      .ie_exts_present             = false,
      .integrity_protection_result = create_integrity_protection_result(security_result.integrity_protection_result),
      .confidentiality_protection_result =
          create_confidentiality_protection_result(security_result.confidentiality_protection_result),
      .ie_exts = {}};
}

/// \brief Converts ASN.1 type to \c security_result_t.
/// \param[in] asn1obj ASN.1 object from which the result is taken.
/// \return The security result, or std::nullopt if the ASN.1 object holds an unsupported value.
[[nodiscard]] inline std::optional<security_result_t>
asn1_to_security_result(const asn1::e1ap::security_result_s& asn1obj)
{
  auto to_integrity_protection_result =
      [](asn1::e1ap::integrity_protection_result_e asn1_result) -> std::optional<integrity_protection_result_t> {
    switch (asn1_result) {
      case asn1::e1ap::integrity_protection_result_opts::performed:
        return integrity_protection_result_t::performed;
      case asn1::e1ap::integrity_protection_result_opts::not_performed:
        return integrity_protection_result_t::not_performed;
      default:
        return std::nullopt;
    }
  };

  auto to_confidentiality_protection_result = [](asn1::e1ap::confidentiality_protection_result_e asn1_result)
      -> std::optional<confidentiality_protection_result_t> {
    switch (asn1_result) {
      case asn1::e1ap::confidentiality_protection_result_opts::performed:
        return confidentiality_protection_result_t::performed;
      case asn1::e1ap::confidentiality_protection_result_opts::not_performed:
        return confidentiality_protection_result_t::not_performed;
      default:
        return std::nullopt;
    }
  };

  std::optional<integrity_protection_result_t> integrity_protection_result =
      to_integrity_protection_result(asn1obj.integrity_protection_result);
  if (!integrity_protection_result.has_value()) {
    return std::nullopt;
  }

  std::optional<confidentiality_protection_result_t> confidentiality_protection_result =
      to_confidentiality_protection_result(asn1obj.confidentiality_protection_result);
  if (!confidentiality_protection_result.has_value()) {
    return std::nullopt;
  }

  return security_result_t{.integrity_protection_result       = *integrity_protection_result,
                           .confidentiality_protection_result = *confidentiality_protection_result};
}

/// \brief Converts type \c security_indication to an ASN.1 type.
/// \param[in] security_ind Security Indication IE contents.
/// \return The ASN.1 object where the result of the conversion is stored.
[[nodiscard]] inline asn1::e1ap::security_ind_s security_indication_to_asn1(security_indication_t security_ind)
{
  auto create_integrity_protection_ind =
      [](integrity_protection_indication_t ind) -> asn1::e1ap::integrity_protection_ind_e {
    switch (ind) {
      case integrity_protection_indication_t::not_needed:
        return asn1::e1ap::integrity_protection_ind_opts::not_needed;
      case integrity_protection_indication_t::preferred:
        return asn1::e1ap::integrity_protection_ind_opts::preferred;
      case integrity_protection_indication_t::required:
        return asn1::e1ap::integrity_protection_ind_opts::required;
      default:
        report_fatal_error("Cannot convert security indication to E1AP type");
    }
  };

  auto create_confidentiality_protection_ind =
      [](confidentiality_protection_indication_t ind) -> asn1::e1ap::confidentiality_protection_ind_e {
    switch (ind) {
      case confidentiality_protection_indication_t::not_needed:
        return asn1::e1ap::confidentiality_protection_ind_opts::not_needed;
      case confidentiality_protection_indication_t::preferred:
        return asn1::e1ap::confidentiality_protection_ind_opts::preferred;
      case confidentiality_protection_indication_t::required:
        return asn1::e1ap::confidentiality_protection_ind_opts::required;
      default:
        report_fatal_error("Cannot convert security indication to E1AP type");
    }
  };

  return asn1::e1ap::security_ind_s{
      .max_ip_datarate_present  = false,
      .ie_exts_present          = false,
      .integrity_protection_ind = create_integrity_protection_ind(security_ind.integrity_protection_ind),
      .confidentiality_protection_ind =
          create_confidentiality_protection_ind(security_ind.confidentiality_protection_ind),
      .max_ip_datarate = asn1::e1ap::max_ip_datarate_s{.ie_exts_present = false,
                                                       .max_ip_rate     = asn1::e1ap::max_ip_rate_e{},
                                                       .ie_exts         = {}},
      .ie_exts         = {}};
}

/// \brief Converts ASN.1 security indication to \c security_indication_t.
/// \param[in] asn1obj ASN.1 object from which the result is taken.
/// \return The security indication, or std::nullopt if the ASN.1 object holds an unsupported value.
[[nodiscard]] inline std::optional<security_indication_t>
asn1_to_security_indication(const asn1::e1ap::security_ind_s& asn1obj)
{
  auto to_integrity_protection_ind =
      [](asn1::e1ap::integrity_protection_ind_e asn1_ind) -> std::optional<integrity_protection_indication_t> {
    switch (asn1_ind) {
      case asn1::e1ap::integrity_protection_ind_opts::not_needed:
        return integrity_protection_indication_t::not_needed;
      case asn1::e1ap::integrity_protection_ind_opts::preferred:
        return integrity_protection_indication_t::preferred;
      case asn1::e1ap::integrity_protection_ind_opts::required:
        return integrity_protection_indication_t::required;
      default:
        return std::nullopt;
    }
  };

  auto to_confidentiality_protection_ind = [](asn1::e1ap::confidentiality_protection_ind_e asn1_ind)
      -> std::optional<confidentiality_protection_indication_t> {
    switch (asn1_ind) {
      case asn1::e1ap::confidentiality_protection_ind_opts::not_needed:
        return confidentiality_protection_indication_t::not_needed;
      case asn1::e1ap::confidentiality_protection_ind_opts::preferred:
        return confidentiality_protection_indication_t::preferred;
      case asn1::e1ap::confidentiality_protection_ind_opts::required:
        return confidentiality_protection_indication_t::required;
      default:
        return std::nullopt;
    }
  };

  std::optional<integrity_protection_indication_t> integrity_protection_ind =
      to_integrity_protection_ind(asn1obj.integrity_protection_ind);
  if (!integrity_protection_ind.has_value()) {
    return std::nullopt;
  }

  std::optional<confidentiality_protection_indication_t> confidentiality_protection_ind =
      to_confidentiality_protection_ind(asn1obj.confidentiality_protection_ind);
  if (!confidentiality_protection_ind.has_value()) {
    return std::nullopt;
  }

  return security_indication_t{.integrity_protection_ind       = *integrity_protection_ind,
                               .confidentiality_protection_ind = *confidentiality_protection_ind};
}

/// \brief Converts ASN.1 PDU session type to \c pdu_session_type_t.
/// \param[in] asn1_pdu_session_type The ASN.1 PDU session type.
/// \return The common type PDU session type, or std::nullopt if the conversion is not supported.
[[nodiscard]] inline std::optional<pdu_session_type_t>
asn1_to_pdu_session_type(asn1::e1ap::pdu_session_type_e asn1_pdu_session_type)
{
  switch (asn1_pdu_session_type) {
    case asn1::e1ap::pdu_session_type_e::pdu_session_type_opts::ipv4:
      return pdu_session_type_t::ipv4;
    case asn1::e1ap::pdu_session_type_e::pdu_session_type_opts::ipv6:
      return pdu_session_type_t::ipv6;
    case asn1::e1ap::pdu_session_type_e::pdu_session_type_opts::ipv4v6:
      return pdu_session_type_t::ipv4v6;
    case asn1::e1ap::pdu_session_type_e::pdu_session_type_opts::ethernet:
      return pdu_session_type_t::ethernet;
    default:
      return std::nullopt;
  }
}

} // namespace ocudu
