// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/ofh/ethernet/ethernet_receiver_metrics.h"
#include "ocudu/ofh/receiver/ofh_receiver_data_flow_metrics.h"
#include <cstdint>

namespace ocudu {
namespace ofh {

/// Open Fronthaul received messages metrics.
struct received_messages_metrics {
  /// Number of OFH messages received on time.
  unsigned nof_on_time_messages;
  /// Number of OFH messages received early.
  unsigned nof_early_messages;
  /// Number of OFH messages received late.
  unsigned nof_late_messages;
  /// Earliest received message in symbol units respect OTA.
  int earliest_rx_msg_in_symbols;
  /// Latest received message in symbol units respect OTA.
  int latest_rx_msg_in_symbols;
};

/// Open Fronthaul reception window closing metrics.
struct closed_rx_window_metrics {
  /// Number of requested uplink symbols that were not fully received within the expected reception window.
  unsigned nof_missing_uplink_symbols;
  /// Number of PRACH context that were not fully received within the expected reception window.
  unsigned nof_missing_prach_contexts;
};

/// Open Fronthaul received messages decoding performance metrics.
struct message_decoding_performance_metrics {
  rx_data_flow_perf_metrics data_processing_metrics;
  rx_data_flow_perf_metrics prach_processing_metrics;
  /// \brief Number of messages received on time in which a sequence identifier error is detected.
  ///
  /// Defined as the RX_SEQID_ERR counter in O-RAN WG4 CUS clause 9.1.
  uint64_t nof_seq_id_err_messages;
  /// \brief Number of messages that the RU did not deliver.
  ///
  /// It has no equivalent in O-RAN WG4 CUS clause 9.1, where the loss is only visible through RX_SEQID_ERR.
  uint64_t nof_lost_messages;
  /// \brief Number of received messages discarded by the receiver.
  ///
  /// A message is discarded when its sequence identifier is a duplicate or left the reordering window, and when its
  /// contents cannot be interpreted. These messages contribute to the RX_ERR_DROP counter defined in O-RAN WG4 CUS
  /// clause 9.1, which accounts for all the messages discarded by the receiver regardless of the reason.
  uint64_t nof_dropped_messages;
  /// \brief Number of messages received out of order and accepted by the reordering window.
  ///
  /// It has no equivalent in O-RAN WG4 CUS clause 9.1, as a reordering that does not exceed the capabilities of the
  /// receiver is not considered an error.
  uint64_t nof_reordered_messages;
};

/// Open Fronthaul receiver metrics.
struct receiver_metrics {
  closed_rx_window_metrics             closed_window_metrics;
  received_messages_metrics            rx_messages_metrics;
  message_decoding_performance_metrics rx_decoding_perf_metrics;
  ether::receiver_metrics              eth_receiver_metrics;
};

} // namespace ofh
} // namespace ocudu
