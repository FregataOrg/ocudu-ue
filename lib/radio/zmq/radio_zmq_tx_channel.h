// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/adt/complex.h"
#include "ocudu/adt/span.h"
#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/radio/radio_configuration.h"
#include "ocudu/radio/radio_event_notifier.h"
#include "ocudu/support/executors/task_executor.h"
#include <chrono>
#include <memory>

namespace ocudu {

/// \brief Radio transmit channel over ZeroMQ socket.
///
/// The samples are handed over in the native 16-bit complex integer format. The channel applies the amplitude gain and
/// converts them into the configured over-the-wire format before they reach the socket.
class radio_zmq_tx_channel
{
public:
  /// Describes the necessary parameters to create a ZMQ Tx channel.
  struct channel_description {
    /// Indicates the socket type.
    int socket_type;
    /// Indicates the address to bind.
    std::string address;
    /// Stream identifier.
    unsigned stream_id;
    /// Channel identifier.
    unsigned channel_id;
    /// Stream identifier string.
    std::string channel_id_str;
    /// Logging level.
    ocudulog::basic_levels log_level;
    /// Indicates the socket send and receive timeout in milliseconds. It is ignored if it is zero.
    unsigned trx_timeout_ms;
    /// Indicates the socket linger timeout in milliseconds. If is ignored if trx_timeout_ms is zero.
    unsigned linger_timeout_ms;
    /// Buffer size.
    unsigned buffer_size;
    /// Format in which the baseband samples are transported over the socket.
    radio_configuration::over_the_wire_format otw_format;
  };

  virtual ~radio_zmq_tx_channel() = default;

  /// Indicates whether the channel was initialized successfully.
  virtual bool is_successful() const = 0;

  virtual void start(uint64_t init_time) = 0;

  virtual void stop() = 0;

  virtual bool align(uint64_t timestamp, std::chrono::milliseconds timeout) = 0;

  /// Sets the linear amplitude gain applied to the transmitted samples.
  virtual void set_gain(float gain_linear) = 0;

  virtual void transmit(span<const ci16_t> data) = 0;
};

/// \brief Creates a ZMQ transmit channel using the over-the-wire format selected in \c config.
///
/// \return A valid channel. Use radio_zmq_tx_channel::is_successful() to verify that it initialized correctly.
std::unique_ptr<radio_zmq_tx_channel>
create_radio_zmq_tx_channel(void*                                            zmq_context,
                            const radio_zmq_tx_channel::channel_description& config,
                            radio_event_notifier&                            notification_handler,
                            task_executor&                                   async_executor);

} // namespace ocudu
