// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ofh_data_flow_uplane_decoding_metrics_collector.h"
#include "ocudu/ofh/receiver/ofh_receiver_metrics.h"

namespace ocudu {
namespace ofh {

/// Open Fronthaul message receiver metrics collector.
class message_receiver_metrics_collector
{
public:
  message_receiver_metrics_collector(bool                                          is_enabled_,
                                     data_flow_message_decoding_metrics_collector& df_uplink_metrics_collector_,
                                     data_flow_message_decoding_metrics_collector& df_prach_metrics_collector_) :
    is_enabled(is_enabled_),
    df_uplink_metrics_collector(df_uplink_metrics_collector_),
    df_prach_metrics_collector(df_prach_metrics_collector_)
  {
  }

  /// Returns true if the metrics collector is enabled, false otherwise.
  bool enabled() const { return is_enabled; }

  /// Updates the PRACH message decoding statistics given the execution time taken by processing a received message.
  void update_prach_stats(std::chrono::nanoseconds exec_latency)
  {
    df_prach_metrics_collector.update_stats(exec_latency);
  }

  /// Updates the uplink data message decoding statistics given the execution time taken by processing a received
  /// message.
  void update_uplink_stats(std::chrono::nanoseconds exec_latency)
  {
    df_uplink_metrics_collector.update_stats(exec_latency);
  }

  /// Updates the number of lost messages by increasing the counter the given value.
  void update_lost_messages(unsigned value) { nof_lost_messages.fetch_add(value, std::memory_order_relaxed); }

  /// Increases dropped messages by one.
  void increase_dropped_messages() { nof_dropped_messages.fetch_add(1, std::memory_order_relaxed); }

  /// Increases the messages with a sequence identifier error by one.
  void increase_seq_id_err_messages() { nof_seq_id_err_messages.fetch_add(1, std::memory_order_relaxed); }

  /// Increases reordered messages by one.
  void increase_reordered_messages() { nof_reordered_messages.fetch_add(1, std::memory_order_relaxed); }

  /// Collects message receiver performance metrics.
  void collect_metrics(message_decoding_performance_metrics& metrics)
  {
    if (!enabled()) {
      return;
    }

    df_uplink_metrics_collector.collect_metrics(metrics.data_processing_metrics);
    df_prach_metrics_collector.collect_metrics(metrics.prach_processing_metrics);
    metrics.nof_seq_id_err_messages = nof_seq_id_err_messages.exchange(0, std::memory_order_relaxed);
    metrics.nof_lost_messages       = nof_lost_messages.exchange(0, std::memory_order_relaxed);
    metrics.nof_dropped_messages    = nof_dropped_messages.exchange(0, std::memory_order_relaxed);
    metrics.nof_reordered_messages  = nof_reordered_messages.exchange(0, std::memory_order_relaxed);
  }

private:
  const bool                                    is_enabled;
  data_flow_message_decoding_metrics_collector& df_uplink_metrics_collector;
  data_flow_message_decoding_metrics_collector& df_prach_metrics_collector;
  /// \brief Number of received OFH messages in which a sequence identifier error is detected, as per the RX_SEQID_ERR
  /// counter defined in O-RAN WG4 CUS clause 9.1.
  ///
  /// Unlike the counters below, which account for the cause of the error, this one counts messages. A message is
  /// counted when it confirms that the RU did not deliver one or more messages, and when it is dropped because its
  /// sequence id was already received or left the reordering window. Messages reordered within the window are not
  /// counted, as the reordering did not exceed the capabilities of the receiver.
  ///
  /// As per the counter definition, only the messages that the RU delivered within the reception window are counted.
  std::atomic<uint64_t> nof_seq_id_err_messages = {0};
  /// \brief Number of OFH messages that the RU did not deliver.
  ///
  /// A message is considered lost when its sequence id leaves the reordering window without having been received.
  std::atomic<uint64_t> nof_lost_messages = {0};
  /// \brief Number of OFH messages dropped.
  ///
  /// A message is dropped when its sequence id was already received, when it is older than the reordering window, or
  /// when its contents cannot be interpreted.
  std::atomic<uint64_t> nof_dropped_messages = {0};
  /// \brief Number of OFH messages received out of order.
  ///
  /// A message is considered reordered when its sequence id is smaller than expected but still within the reordering
  /// window, and therefore it is processed instead of being dropped.
  std::atomic<uint64_t> nof_reordered_messages = {0};
};

} // namespace ofh
} // namespace ocudu
