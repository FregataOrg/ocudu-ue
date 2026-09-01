// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_zmq_rx_channel.h"
#include "radio_zmq_rx_channel_fsm.h"
#include "radio_zmq_timer.h"
#include "ocudu/adt/blocking_queue.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/sc_prod.h"
#include "ocudu/ocuduvec/zero.h"
#include "ocudu/support/synchronization/stop_event.h"
#include "ocudu/support/synchronization/sync_event.h"
#include <set>
#include <zmq.h>

using namespace ocudu;

/// Lists the supported socket types.
static const std::set<int> VALID_SOCKET_TYPES = {ZMQ_REQ};
/// Wait time after a buffer try push failed.
static constexpr std::chrono::microseconds circ_buffer_try_push_sleep{1};
/// Wait time after a buffer try pop failed.
static constexpr std::chrono::microseconds circ_buffer_try_pop_sleep{1};

namespace {

/// \brief Radio receive channel over a ZeroMQ socket transporting samples as \c wire_sample_type.
///
/// \tparam wire_sample_type Sample format carried by the socket, either \c ci16_t or \c cf_t.
template <typename wire_sample_type>
class radio_zmq_rx_channel_impl : public radio_zmq_rx_channel
{
  /// Set to true if the over-the-wire format matches the native baseband format.
  static constexpr bool is_native_wire_format = std::is_same_v<wire_sample_type, ci16_t>;

  /// Indicates the stream identifier. Used for notifying events.
  unsigned stream_id;
  /// Channel identifier. Used for notifying events.
  unsigned channel_id;
  /// Indicates the current state of the stream.
  radio_zmq_rx_channel_fsm state_fsm;
  /// Stop control.
  rt_stop_event_source stop_control;
  /// ZMQ socket.
  void* sock = nullptr;
  /// ZMQ socket type.
  int socket_type;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Stores receive buffer.
  blocking_queue<wire_sample_type> circular_buffer;
  /// Reception buffer.
  std::vector<wire_sample_type> buffer;
  /// Holds the samples in the over-the-wire format. Unused when the samples are dequeued as they are requested.
  std::vector<wire_sample_type> wire_scratch;
  /// \brief Holds the samples while the gain is applied in the floating-point domain.
  ///
  /// Only used when the over-the-wire format is the native one and the gain is not unity. Otherwise the gain is fused
  /// into the format conversion and this buffer is left empty.
  std::vector<cf_t> gain_scratch;
  /// Linear amplitude gain. Atomic for lock-free concurrent set/read.
  std::atomic<float> channel_gain = {1.0F};
  /// Notification handler.
  radio_event_notifier& notification_handler;
  /// Asynchronous task executor.
  task_executor& async_executor;

public:
  radio_zmq_rx_channel_impl(void*                      zmq_context,
                            const channel_description& config,
                            radio_event_notifier&      notification_handler_,
                            task_executor&             async_executor_) :
    stream_id(config.stream_id),
    channel_id(config.channel_id),
    socket_type(config.socket_type),
    logger(ocudulog::fetch_basic_logger(config.channel_id_str, false)),
    circular_buffer(config.buffer_size),
    buffer(config.buffer_size),
    wire_scratch(config.buffer_size),
    gain_scratch(is_native_wire_format ? config.buffer_size : 0),
    notification_handler(notification_handler_),
    async_executor(async_executor_)
  {
    // Set log level.
    logger.set_level(config.log_level);

    // Validate the socket type.
    if (VALID_SOCKET_TYPES.count(config.socket_type) == 0) {
      logger.error("Invalid receiver type {} ({}).", config.socket_type, config.address);
      return;
    }

    // Create socket.
    sock = ::zmq_socket(zmq_context, config.socket_type);
    if (sock == nullptr) {
      logger.error("Failed to open receiver socket ({}). {}.", config.address, ::zmq_strerror(::zmq_errno()));
      return;
    }

    // Bind socket.
    logger.info("Connecting to address {}.", config.address);
    if (::zmq_connect(sock, config.address.c_str()) == -1) {
      logger.error("Failed to bind receiver socket ({}). {}.", config.address, ::zmq_strerror(::zmq_errno()));
      return;
    }

    // If a timeout is set...
    if (config.trx_timeout_ms) {
      int timeout = config.trx_timeout_ms;

      // Set receive timeout.
      if (::zmq_setsockopt(sock, ZMQ_RCVTIMEO, &timeout, sizeof(timeout)) == -1) {
        logger.error("Failed to set receive timeout on tx socket. {}.", ::zmq_strerror(::zmq_errno()));
        return;
      }

      // Set send timeout.
      if (::zmq_setsockopt(sock, ZMQ_SNDTIMEO, &timeout, sizeof(timeout)) == -1) {
        logger.error("Failed to set send timeout on tx socket. {}.", ::zmq_strerror(::zmq_errno()));
        return;
      }

      // Set linger timeout.
      timeout = config.linger_timeout_ms;
      if (::zmq_setsockopt(sock, ZMQ_LINGER, &timeout, sizeof(timeout)) == -1) {
        logger.error("Failed to set linger timeout on tx socket. {}.", ::zmq_strerror(::zmq_errno()));
        return;
      }
    }

    // Indicate the initialization was successful.
    state_fsm.init_successful();
  }

  ~radio_zmq_rx_channel_impl() override
  {
    // Close socket if opened.
    if (sock != nullptr) {
      ::zmq_close(sock);
      sock = nullptr;
    }
  }

  bool is_successful() const override { return state_fsm.is_running(); }

  void set_gain(float gain_linear) override { channel_gain.store(gain_linear, std::memory_order_relaxed); }

  void receive(span<ci16_t> data) override
  {
    auto token = stop_control.get_token();
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      ocuduvec::zero(data);
      return;
    }

    logger.debug("Requested to receive {} samples.", data.size());

    float gain = channel_gain.load(std::memory_order_relaxed);

    if constexpr (is_native_wire_format) {
      // Unity gain: the samples are dequeued directly into the output.
      if (gain == 1.0F) {
        receive_wire_format(data);
        return;
      }

      // Otherwise, apply the gain in the floating-point domain. A conversion scale of 1.0 casts between int16 and
      // float without rescaling, so it cancels across the round trip and the gain is the only operation applied.
      span<ci16_t> wire = span<ci16_t>(wire_scratch).first(data.size());
      span<cf_t>   view = span<cf_t>(gain_scratch).first(data.size());
      receive_wire_format(wire);
      ocuduvec::convert(view, wire, 1.0F);
      ocuduvec::sc_prod(view, view, gain);
      ocuduvec::convert(data, view, 1.0F);
    } else {
      // convert() multiplies the samples by the scale, so scaling it by the gain applies both in a single pass.
      span<cf_t> view = span<cf_t>(wire_scratch).first(data.size());
      receive_wire_format(view);
      ocuduvec::convert(data, view, ocuduvec::scaling_factor_cf_to_ci16 * gain);
    }
  }

  void start() override
  {
    stop_control.reset();

    sync_event start_event;
    if (not async_executor.defer(
            [this, stop_token = stop_control.get_token(), start_token = start_event.get_token()]() mutable {
              // Eagerly signal that we started.
              start_token.reset();
              run_async();
            })) {
      logger.error("Unable to initiate radio zmq execution");
      return;
    }
    start_event.wait();
  }

  void stop() override
  {
    logger.debug("Stopping...");
    state_fsm.stop();
    stop_control.stop();
    logger.debug("Stopped successfully.");
  }

private:
  /// Pops received samples in the over-the-wire format, zeroing the output if the channel stops meanwhile.
  void receive_wire_format(span<wire_sample_type> data)
  {
    // Create and start a timer to inform about deadlocks.
    radio_zmq_timer timer(true);

    // Try to read samples from circular buffer.
    unsigned count = 0;
    while (state_fsm.is_running() && (count != data.size())) {
      // Try to pop samples.
      unsigned popped = circular_buffer.try_pop(data.begin() + count, data.end());

      // Wait some time before trying again.
      if (popped == 0) {
        std::this_thread::sleep_for(circ_buffer_try_pop_sleep);
      }

      // Check if an excess of time passed while trying to read samples.
      if (timer.is_expired()) {
        logger.info("Waiting for reading samples. Completed {} of {} samples.", count, data.size());
        timer.start();
      }

      // Increment count.
      count += popped;
    }

    if (!state_fsm.is_running()) {
      ocuduvec::zero(data);
    }
  }

  void send_request()
  {
    // Receive Transmit request if socket type is REPLY and no request is available.
    if (socket_type == ZMQ_REQ) {
      // Receive request.
      uint8_t dummy = 0;
      int     n     = ::zmq_send(sock, &dummy, sizeof(dummy), 0);

      // Request received.
      if (n > 0) {
        logger.debug("Socket sent request.");
        state_fsm.request_sent();
        return;
      }

      // Error.
      if (n < 0) {
        // Error happened.
        int err = ::zmq_errno();
        if (err == EFSM || err == EAGAIN) {
          // Ignore timeout and FSM error.
          logger.debug("Exception to send request. {}.", ::zmq_strerror(::zmq_errno()));
        } else {
          // This error cannot be ignored.
          logger.error("Socket failed to send request. {}.", ::zmq_strerror(::zmq_errno()));
          state_fsm.on_error();
          return;
        }
      }
    }

    // Implement other socket types here.
    // ...
  }

  void receive_response()
  {
    // Otherwise, send samples over socket.
    int sample_size = sizeof(wire_sample_type);
    int nbytes      = buffer.size() * sample_size;
    int n           = ::zmq_recv(sock, (void*)buffer.data(), nbytes, ZMQ_DONTWAIT);

    // Make sure the received message has not been truncated.
    if (n > nbytes) {
      logger.error("Truncated {} bytes in ZMQ message.", n - nbytes);
      state_fsm.on_error();
      return;
    }

    // Check if an error occurred.
    if (n < 0) {
      // Error happened.
      int err = ::zmq_errno();
      if (err == EFSM || err == EAGAIN) {
        // Ignore timeout and FSM error.
        return;
      }

      // This error cannot be ignored.
      logger.error("Socket failed to receive DATA. {}.", ::zmq_strerror(::zmq_errno()));
      state_fsm.on_error();
      return;
    }

    // Make sure the received number of bytes is consistent with the sample number of bytes.
    if (n % sample_size != 0) {
      logger.error("Socket failed to receive DATA. Invalid number of bytes {}%{}={}.", n, sample_size, n % sample_size);
      state_fsm.on_error();
      return;
    }

    // Convert number of bytes to samples.
    unsigned nsamples = n / sample_size;
    logger.debug("Socket received {} samples.", nsamples);

    // Make sure the buffer size has not been exceeded.
    report_fatal_error_if_not(nsamples <= buffer.size(),
                              "Buffer overflow. Buffer size ({}) is not enough for the received number of samples ({})",
                              buffer.size(),
                              nsamples);

    unsigned count = 0;
    while (state_fsm.is_running() && (count != nsamples)) {
      // Try to write samples into the buffer.
      unsigned pushed = circular_buffer.try_push(buffer.begin() + count, buffer.begin() + nsamples);

      // Check if the push was successful.
      if (pushed == 0) {
        // Notify buffer overflow.
        radio_event_notifier::event_description event = {.stream_id  = stream_id,
                                                         .channel_id = channel_id,
                                                         .source     = radio_event_source::RECEIVE,
                                                         .type       = radio_event_type::OVERFLOW,
                                                         .timestamp  = std::nullopt};
        notification_handler.on_radio_rt_event(event);

        // Wait some time before trying again.
        std::this_thread::sleep_for(circ_buffer_try_push_sleep);
      }

      // Increment sample count.
      count += pushed;
    }

    // If successful transition to wait for data.
    state_fsm.data_received();
  }

  void run_async()
  {
    auto token = stop_control.get_token();
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      return;
    }

    // Transmit request if it has no pending response, otherwise receive response.
    if (!state_fsm.has_pending_response()) {
      send_request();
    } else {
      receive_response();
    }

    // Check if the state timer expired.
    if (state_fsm.has_wait_expired()) {
      logger.info("Waiting for {}.", state_fsm.has_pending_response() ? "data" : "request");
    }

    // Feedback task if not stopped.
    if (state_fsm.is_running()) {
      if (not async_executor.defer([this, tk = std::move(token)]() { run_async(); })) {
        logger.error("Unable to enqueue radio zmq async task");
      }
    } else {
      logger.debug("Stopped asynchronous task.");
      state_fsm.async_task_stopped();
    }
  }
};

} // namespace

std::unique_ptr<radio_zmq_rx_channel>
ocudu::create_radio_zmq_rx_channel(void*                                            zmq_context,
                                   const radio_zmq_rx_channel::channel_description& config,
                                   radio_event_notifier&                            notification_handler,
                                   task_executor&                                   async_executor)
{
  // The default format keeps the complex float representation understood by the GNU Radio ZMQ blocks.
  if (config.otw_format == radio_configuration::over_the_wire_format::SC16) {
    return std::make_unique<radio_zmq_rx_channel_impl<ci16_t>>(
        zmq_context, config, notification_handler, async_executor);
  }
  return std::make_unique<radio_zmq_rx_channel_impl<cf_t>>(zmq_context, config, notification_handler, async_executor);
}
