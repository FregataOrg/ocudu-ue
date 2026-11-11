// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ofh_message_receiver_impl.h"
#include "ofh_rx_window_checker.h"
#include "ocudu/adt/format.h"
#include "ocudu/instrumentation/traces/ofh_traces.h"
#include "ocudu/ofh/ofh_eaxc.h"
#include "ocudu/ofh/ofh_eaxc_formatters.h"

using namespace ocudu;
using namespace ofh;

/// Returns the combined uplink/PRACH reception list: the uplink eAxCs followed by the PRACH eAxCs that are not
/// already in the uplink list, so an uplink eAxC keeps its uplink list index in the combined list.
static static_vector<eaxc_id_t, 2 * MAX_NOF_SUPPORTED_EAXC>
combine_ul_prach_eaxc(const static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC>& ul_eaxc,
                      const static_vector<eaxc_id_t, MAX_NOF_SUPPORTED_EAXC>& prach_eaxc)
{
  static_vector<eaxc_id_t, 2 * MAX_NOF_SUPPORTED_EAXC> combined;
  for (const auto& eaxc : ul_eaxc) {
    combined.push_back(eaxc);
  }
  for (const auto& eaxc : prach_eaxc) {
    if (position_of_eaxc_in_list(ul_eaxc, eaxc).has_value()) {
      continue;
    }
    combined.push_back(eaxc);
  }

  return combined;
}

message_receiver_impl::message_receiver_impl(const message_receiver_config&  config,
                                             message_receiver_dependencies&& dependencies) :
  logger(*dependencies.logger),
  sector_id(config.sector),
  nof_symbols(config.nof_symbols),
  scs(config.scs),
  vlan_params(config.vlan_params),
  prach_eaxc(config.prach_eaxc),
  ul_eaxc(config.ul_eaxc),
  ul_prach_eaxc(combine_ul_prach_eaxc(config.ul_eaxc, config.prach_eaxc)),
  warn_unreceived_frames_on_first_rx_message(config.warn_unreceived_frames ==
                                             warn_unreceived_ru_frames::after_traffic_detection),
  window_checker(*dependencies.window_checker),
  window_handler(*dependencies.window_handler),
  ul_seq_id_checker(std::move(dependencies.ul_seq_id_checker)),
  vlan_decoder(std::move(dependencies.eth_frame_decoder)),
  ecpri_decoder(std::move(dependencies.ecpri_decoder)),
  data_flow_uplink(std::move(dependencies.data_flow_uplink)),
  data_flow_prach(std::move(dependencies.data_flow_prach)),
  metrics_collector(config.are_metrics_enabled,
                    data_flow_uplink->get_metrics_collector(),
                    data_flow_prach->get_metrics_collector())
{
  ocudu_assert(vlan_decoder, "Invalid VLAN decoder");
  ocudu_assert(ecpri_decoder, "Invalid eCPRI decoder");
  ocudu_assert(data_flow_uplink, "Invalid uplink IQ data flow");
  ocudu_assert(data_flow_prach, "Invalid uplink PRACH IQ data flow");
  ocudu_assert(ul_seq_id_checker, "Invalid uplink sequence id checker");
}

void message_receiver_impl::on_new_frame(ether::unique_rx_buffer buffer)
{
  process_new_frame(std::move(buffer));
}

void message_receiver_impl::process_new_frame(ether::unique_rx_buffer buffer)
{
  span<const uint8_t> payload = buffer.data();

  // Creates and starts the execution time measurer.
  time_execution_measurer meas(metrics_collector.enabled());

  ether::vlan_frame_params eth_params;
  span<const uint8_t>      ecpri_pdu = vlan_decoder->decode(payload, eth_params);
  if (OCUDU_UNLIKELY(ecpri_pdu.empty() || should_ethernet_frame_be_filtered(eth_params))) {
    return;
  }

  ecpri::packet_parameters ecpri_params;
  span<const uint8_t>      ofh_pdu = ecpri_decoder->decode(ecpri_pdu, ecpri_params);
  if (OCUDU_UNLIKELY(ofh_pdu.empty() || should_ecpri_packet_be_filtered(ecpri_params))) {
    metrics_collector.increase_ecpri_corrupted_messages();
    return;
  }

  // Command the rx windown handler to start logging unreceived RU frames.
  if (OCUDU_UNLIKELY(warn_unreceived_frames_on_first_rx_message)) {
    window_handler.start_logging_unreceived_messages();
    warn_unreceived_frames_on_first_rx_message = false;
  }

  const ecpri::iq_data_parameters& ecpri_iq_params = std::get<ecpri::iq_data_parameters>(ecpri_params.type_params);
  const eaxc_id_t                  eaxc            = eaxc_id_t{ecpri_iq_params.pc_id};

  std::optional<slot_symbol_point> slot_point = uplane_peeker::peek_slot_symbol_point(ofh_pdu, nof_symbols, scs);
  if (OCUDU_UNLIKELY(!slot_point)) {
    logger.info("Sector#{}: dropped received Open Fronthaul User-Plane packet as the slot could not be peeked",
                sector_id);
    return;
  }

  // Fill the reception window statistics.
  window_checker.update_rx_window_statistics(*slot_point);

  // Peek the filter index and check that it is valid.
  std::optional<filter_index_type> filter_type = uplane_peeker::peek_filter_index(ofh_pdu);
  if (OCUDU_UNLIKELY(!filter_type)) {
    logger.info("Sector#{}: dropped received Open Fronthaul User-Plane message as the filter index could not be peeked",
                sector_id);
    return;
  }

  trace_point decode_tp = ofh_tracer.now();
  if (is_a_prach_message(*filter_type)) {
    // The index of the eAxC in the PRACH reception list selects the PRACH buffer port the received data belongs to.
    std::optional<eaxc_index_t> prach_eaxc_index = position_of_eaxc_in_list(prach_eaxc, eaxc);
    if (OCUDU_UNLIKELY(!prach_eaxc_index.has_value())) {
      metrics_collector.increase_prach_dropped_messages();
      logger.info(
          "Sector#{}: dropped received Open Fronthaul User-Plane packet as the decoded filter index is for PRACH "
          "but the eAxC value '{}' is not configured in the PRACH reception list",
          sector_id,
          eaxc);
      return;
    }

    // The uplink and PRACH messages share one checker keyed by the index in the combined uplink/PRACH list, so a
    // shared eAxC identifier is checked against a single sequence identifier stream.
    const eaxc_index_t ul_prach_eaxc_index = *position_of_eaxc_in_list(ul_prach_eaxc, eaxc);

    int nof_skipped_seq_id =
        verify_sequence_identifier(*ul_seq_id_checker, eaxc, ul_prach_eaxc_index, (ecpri_iq_params.seq_id >> 8));

    data_flow_prach->decode_type1_message(eaxc, *prach_eaxc_index, ofh_pdu, nof_skipped_seq_id == 0);
    metrics_collector.update_prach_stats(meas.stop());
    ofh_tracer << trace_event("ofh_receiver_decode_prach", decode_tp);
    return;
  }

  // The index of the eAxC in the uplink reception list selects the resource grid port the received data belongs to.
  // It is also the index in the combined uplink/PRACH list, as the combined list starts with the uplink eAxCs.
  std::optional<eaxc_index_t> ul_eaxc_index = position_of_eaxc_in_list(ul_eaxc, eaxc);
  if (OCUDU_UNLIKELY(!ul_eaxc_index.has_value())) {
    metrics_collector.increase_uplink_dropped_messages();
    logger.info(
        "Sector#{}: dropped received Open Fronthaul User-Plane packet as the decoded filter index is for uplink "
        "data but the eAxC value '{}' is not configured in the uplink reception list",
        sector_id,
        eaxc);
    return;
  }

  int nof_skipped_seq_id =
      verify_sequence_identifier(*ul_seq_id_checker, eaxc, *ul_eaxc_index, (ecpri_iq_params.seq_id >> 8));

  data_flow_uplink->decode_type1_message(eaxc, *ul_eaxc_index, ofh_pdu, nof_skipped_seq_id == 0);
  metrics_collector.update_uplink_stats(meas.stop());
  ofh_tracer << trace_event("ofh_receiver_decode_data", decode_tp);
}

int message_receiver_impl::verify_sequence_identifier(sequence_id_checker& checker,
                                                      eaxc_id_t            eaxc,
                                                      eaxc_index_t         eaxc_index,
                                                      uint8_t              seq_id)
{
  int nof_skipped_seq_id = checker.update_and_compare_seq_id(eaxc_index, seq_id);

  // A message is from the past. It is not dropped, as it may have been delivered out of order and still fall inside
  // the reception window.
  if (OCUDU_UNLIKELY(nof_skipped_seq_id < 0)) {
    metrics_collector.increase_past_seq_id_messages();

    logger.info("Sector#{}: Open Fronthaul receiver detected User-Plane packet for eAxC value '{}' with an eCPRI "
                "sequence identifier from the past",
                sector_id,
                eaxc);
  } else if (OCUDU_UNLIKELY(nof_skipped_seq_id > 0)) {
    metrics_collector.update_future_seq_id_messages(nof_skipped_seq_id);

    // A jump in sequence identifiers can be a result of out of order delivery, meaning that the skipped identifiers
    // are only potentially lost - they can be received later on.
    logger.info("Sector#{}: potentially lost '{}' Open Fronthaul User-Plane packets sent by the RU for eAxC value '{}'",
                sector_id,
                nof_skipped_seq_id,
                eaxc);
  }

  return nof_skipped_seq_id;
}

bool message_receiver_impl::should_ecpri_packet_be_filtered(const ecpri::packet_parameters& ecpri_params) const
{
  if (OCUDU_UNLIKELY(ecpri_params.header.msg_type != ecpri::message_type::iq_data)) {
    logger.info(
        "Sector#{}: dropped received Open Fronthaul User-Plane packet as decoded eCPRI message type is not for IQ data",
        sector_id);

    return true;
  }

  const auto& ecpri_iq_params = std::get<ecpri::iq_data_parameters>(ecpri_params.type_params);
  // The combined uplink/PRACH reception list contains every eAxC accepted for reception.
  if (OCUDU_UNLIKELY(std::find(ul_prach_eaxc.begin(), ul_prach_eaxc.end(), ecpri_iq_params.pc_id) ==
                     ul_prach_eaxc.end())) {
    logger.info("Sector#{}: dropped received Open Fronthaul User-Plane packet as decoded eAxC value '{}' is not "
                "configured in reception",
                sector_id,
                ecpri_iq_params.pc_id);

    return true;
  }

  return false;
}

bool message_receiver_impl::should_ethernet_frame_be_filtered(const ether::vlan_frame_params& eth_params) const
{
  if (OCUDU_UNLIKELY(eth_params.mac_src_address != vlan_params.mac_src_address)) {
    logger.debug("Sector#{}: dropped received Ethernet frame as source MAC addresses do not match (detected={:02X}, "
                 "expected={:02X})",
                 sector_id,
                 fmt::join(eth_params.mac_src_address, ":"),
                 fmt::join(vlan_params.mac_src_address, ":"));

    return true;
  }

  if (OCUDU_UNLIKELY(eth_params.mac_dst_address != vlan_params.mac_dst_address)) {
    logger.debug(
        "Sector#{}: dropped received Ethernet frame as destination MAC addresses do not match match (detected={:02X}, "
        "expected={:02X})",
        sector_id,
        fmt::join(eth_params.mac_dst_address, ":"),
        fmt::join(vlan_params.mac_dst_address, ":"));

    return true;
  }

  if (OCUDU_UNLIKELY(eth_params.eth_type != vlan_params.eth_type)) {
    logger.info("Sector#{}: dropped received Ethernet frame as decoded Ethernet type is '{}' but expected '{}'",
                sector_id,
                eth_params.eth_type,
                vlan_params.eth_type);

    return true;
  }

  return false;
}
