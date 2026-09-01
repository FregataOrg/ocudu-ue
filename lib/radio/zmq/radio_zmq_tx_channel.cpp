// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "radio_zmq_tx_channel.h"
#include "radio_zmq_tx_channel_fsm.h"
#include "ocudu/adt/blocking_queue.h"
#include "ocudu/ocuduvec/conversion.h"
#include "ocudu/ocuduvec/sc_prod.h"
#include "ocudu/support/synchronization/stop_event.h"
#include "ocudu/support/synchronization/sync_event.h"
#include <atomic>
#include <set>
#include <zmq.h>

using namespace ocudu;

static const std::set<int> VALID_SOCKET_TYPES = {ZMQ_REP};
/// Wait time after a buffer try push failed.
static constexpr std::chrono::microseconds circ_buffer_try_push_sleep{1};
/// Maximum number of trials for binding.
static constexpr unsigned BIND_MAX_TRIALS = 10;
/// Sleep time after a bind failure in seconds.
static constexpr unsigned BIND_FAILURE_SLEEP_SECONDS = 1;

namespace {

/// \brief Radio transmit channel over a ZeroMQ socket transporting samples as \c wire_sample_type.
///
/// \tparam wire_sample_type Sample format carried by the socket, either \c ci16_t or \c cf_t.
template <typename wire_sample_type>
class radio_zmq_tx_channel_impl : public radio_zmq_tx_channel
{
  /// Set to true if the over-the-wire format matches the native baseband format.
  static constexpr bool is_native_wire_format = std::is_same_v<wire_sample_type, ci16_t>;

  /// Indicates the stream identifier.
  unsigned stream_id;
  /// Channel identifier.
  unsigned channel_id;
  /// Indicates the stream identifier string.
  std::string channel_id_str;
  /// Indicates the current state of the stream.
  radio_zmq_tx_channel_fsm state_fsm;
  /// ZMQ socket.
  void* sock = nullptr;
  /// ZMQ socket type.
  int socket_type;
  /// Logger.
  ocudulog::basic_logger& logger;
  /// Stores transmit buffer.
  blocking_queue<wire_sample_type> circular_buffer;
  /// Transmission buffer.
  std::vector<wire_sample_type> buffer;
  /// Holds the samples converted to the over-the-wire format. Unused when the samples are queued as they are given.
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
  /// Indicates the number of transmitted samples. Protected for concurrent read-write.
  std::atomic<uint64_t> sample_count = {0};
  /// Protects concurrent transmit alignment operations from the receiver thread.
  std::mutex              transmit_alignment_mutex;
  std::condition_variable transmit_alignment_cvar;
  /// Stop control.
  rt_stop_event_source stop_control;
  std::atomic<bool>    is_tx_enabled = {false};

public:
  radio_zmq_tx_channel_impl(void*                      zmq_context,
                            const channel_description& config,
                            radio_event_notifier&      notification_handler_,
                            task_executor&             async_executor_) :
    stream_id(config.stream_id),
    channel_id(config.channel_id),
    channel_id_str(config.channel_id_str),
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
      logger.error("Invalid transmitter type {} ({}).", config.socket_type, config.address);
      return;
    }

    // Create socket.
    sock = ::zmq_socket(zmq_context, config.socket_type);
    if (sock == nullptr) {
      logger.error("Failed to open transmitter socket ({}). {}.", config.address, ::zmq_strerror(::zmq_errno()));
      return;
    }

    // Bind socket.
    logger.info("Binding to address {}.", config.address);
    bool     bind_success     = false;
    unsigned bind_trial_count = 0;
    while (!bind_success && bind_trial_count != BIND_MAX_TRIALS) {
      // Sleep if it is not the first trial.
      if (bind_trial_count != 0) {
        ::zmq_sleep(BIND_FAILURE_SLEEP_SECONDS);
      }

      // Try to bind.
      bind_success = (::zmq_bind(sock, config.address.c_str()) == 0);
      if (!bind_success) {
        // Unhandled error.
        if (::zmq_errno() != EADDRINUSE) {
          break;
        }

        // Address already in use error.
        logger.warning("Failed to bind transmitter socket ({}). {}. Trying in 1 seconds.",
                       config.address,
                       ::zmq_strerror(::zmq_errno()));
        bind_trial_count++;
      }
    }

    if (!bind_success) {
      logger.error("Failed to bind transmitter socket ({}). {}.", config.address, ::zmq_strerror(::zmq_errno()));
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

  ~radio_zmq_tx_channel_impl() override
  {
    // Close socket if opened.
    if (sock != nullptr) {
      ::zmq_close(sock);
      sock = nullptr;
    }
  }

  bool is_successful() const override { return state_fsm.is_initiated(); }

  void set_gain(float gain_linear) override { channel_gain.store(gain_linear, std::memory_order_relaxed); }

  void transmit(span<const ci16_t> data) override
  {
    auto token = stop_control.get_token();
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      return;
    }

    logger.debug("Requested to transmit {} samples.", data.size());

    // Protect concurrent alignment and transmit.
    std::scoped_lock lock(transmit_alignment_mutex);

    // Actual baseband transmission.
    transmit_samples(to_wire_format(data));

    // Indicate that transmit is enabled.
    is_tx_enabled = true;

    // Notify transmission.
    transmit_alignment_cvar.notify_all();
  }

  bool align(uint64_t timestamp, std::chrono::milliseconds timeout) override
  {
    auto token = stop_control.get_token();
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      return false;
    }

    unsigned count = 0;

    // Early return if alignment is unnecessary.
    if (sample_count >= timestamp) {
      // Return true if the timestamp is in the past.
      return sample_count > timestamp;
    }

    // Protect concurrent alignment and transmit.
    std::unique_lock<std::mutex> lock(transmit_alignment_mutex);

    // If the channel has never transmitted, skip wait.
    if (is_tx_enabled && (timeout.count() != 0)) {
      // Otherwise, wait for the transmitter to transmit.
      bool is_not_timeout =
          transmit_alignment_cvar.wait_for(lock, timeout, [this, timestamp]() { return sample_count >= timestamp; });
      if (is_not_timeout) {
        return sample_count > timestamp;
      }
      logger.debug("Transmit timed out. Enabling transmit zeros.");
      is_tx_enabled = false;
    }

    // Zero is the same value in every over-the-wire format, so the samples are queued without conversion.
    std::array<wire_sample_type, 1024> zero_buffer = {};
    // Transmit zeros until the sample count reaches the timestamp.
    while (sample_count < timestamp && state_fsm.is_running()) {
      unsigned               to_send = std::min(zero_buffer.size(), timestamp - sample_count);
      span<wire_sample_type> zeros   = span<wire_sample_type>(zero_buffer.begin(), to_send);
      transmit_samples(zeros);
      count += zeros.size();
    }

    if (count > 0) {
      logger.debug("Aligned with {} zeros.", count);
    }
    return false;
  }

  void start(uint64_t init_time) override
  {
    stop_control.reset();

    sample_count = init_time;

    // Start processing.
    state_fsm.on_start();
    sync_event start_event;
    if (not async_executor.defer(
            [this, stop_token = stop_control.get_token(), start_token = start_event.get_token()]() mutable {
              // Eagerly signal that we started.
              start_token.reset();
              run_async();
            })) {
      logger.error("Unable to initiate radio zmq tx async task");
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
  /// \brief Applies the channel gain and converts the samples into the over-the-wire format.
  ///
  /// \return A view of the samples ready to be queued. It aliases \c data when neither conversion nor scaling is
  /// required.
  span<const wire_sample_type> to_wire_format(span<const ci16_t> data)
  {
    float gain = channel_gain.load(std::memory_order_relaxed);

    if constexpr (is_native_wire_format) {
      // Unity gain: the samples are queued as they are given.
      if (gain == 1.0F) {
        return data;
      }

      // Otherwise, apply the gain in the floating-point domain. A conversion scale of 1.0 casts between int16 and
      // float without rescaling, so it cancels across the round trip and the gain is the only operation applied.
      span<cf_t>   view   = span<cf_t>(gain_scratch).first(data.size());
      span<ci16_t> scaled = span<ci16_t>(wire_scratch).first(data.size());
      ocuduvec::convert(view, data, 1.0F);
      ocuduvec::sc_prod(view, view, gain);
      ocuduvec::convert(scaled, view, 1.0F);
      return scaled;
    } else {
      // convert() divides the samples by the scale, so dividing the scale by the gain applies both in a single pass.
      span<cf_t> view = span<cf_t>(wire_scratch).first(data.size());
      ocuduvec::convert(view, data, ocuduvec::scaling_factor_ci16_to_cf / gain);
      return view;
    }
  }

  void receive_request()
  {
    // Receive Transmit request is socket type is REPLY and no request is available.
    if (socket_type == ZMQ_REP) {
      // Receive request.
      uint8_t dummy = 0;
      int     n     = ::zmq_recv(sock, &dummy, sizeof(dummy), ZMQ_DONTWAIT);

      // Request received.
      if (n > 0) {
        logger.debug("Socket received request.");
        state_fsm.request_received();
        return;
      }

      // Error.
      if (n < 0) {
        // Error happened.
        int err = ::zmq_errno();
        if (err == EFSM || err == EAGAIN) {
          // Ignore timeout and FSM error.
        } else {
          // This error cannot be ignored.
          logger.error("Socket failed to receive request. {}.", ::zmq_strerror(::zmq_errno()));
          state_fsm.on_error();
          return;
        }
      }
    }

    // Implement other socket types here.
    // ...
  }

  void send_response()
  {
    // Try popping samples until the circular buffer is empty.
    unsigned count = circular_buffer.try_pop(buffer.begin(), buffer.end());

    // Check if it is still running.
    if (!state_fsm.is_running()) {
      return;
    }

    // If no samples are available return without transitioning state.
    if (count == 0) {
      return;
    }

    // Otherwise, send samples over socket.
    int nbytes = count * sizeof(wire_sample_type);
    int n      = ::zmq_send(sock, (void*)buffer.data(), nbytes, 0);

    // Check if an error occurred.
    if (n < 0) {
      logger.error("Exception to transmit data. {}.", ::zmq_strerror(::zmq_errno()));
      state_fsm.on_error();
      return;
    }

    // Check if the number of bytes is correct.
    if (n != nbytes) {
      logger.error("Failed to transmit data. Unmatched number of bytes {}!={}.", n, nbytes);
      state_fsm.on_error();
      return;
    }

    logger.debug("Socket sent {} samples.", count);

    // If successful transition to wait for data.
    state_fsm.data_sent();
  }

  void run_async()
  {
    auto token = stop_control.get_token();
    if (OCUDU_UNLIKELY(token.is_stop_requested())) {
      return;
    }

    // Receive request if there is no pending request. Otherwise, send response.
    if (!state_fsm.has_pending_request()) {
      receive_request();
    } else {
      send_response();
    }

    // Check if the state timer expired.
    if (state_fsm.has_wait_expired()) {
      logger.info("Waiting for {}.", state_fsm.has_pending_request() ? "data" : "request");
    }

    // Feedback task if not stopped.
    if (state_fsm.is_running()) {
      if (not async_executor.defer([this, tk = std::move(token)]() { run_async(); })) {
        logger.error("Unable to initiate async task");
      }
    } else {
      logger.debug("Stopped asynchronous task.");
      state_fsm.async_task_stopped();
    }
  }

  void transmit_samples(span<const wire_sample_type> data)
  {
    unsigned count = 0;
    while (state_fsm.is_running() && (count != data.size())) {
      // Try to write data into the circular buffer.
      unsigned pushed = circular_buffer.try_push(data.begin() + count, data.end());

      // Check if the push was successful.
      if (pushed == 0) {
        // Notify buffer overflow.
        radio_event_notifier::event_description event = {.stream_id  = stream_id,
                                                         .channel_id = channel_id,
                                                         .source     = radio_event_source::TRANSMIT,
                                                         .type       = radio_event_type::OVERFLOW,
                                                         .timestamp  = std::nullopt};
        notification_handler.on_radio_rt_event(event);

        // Wait some time before trying again.
        std::this_thread::sleep_for(circ_buffer_try_push_sleep);
      }

      // Increment sample count.
      count += pushed;
    }

    // Increment timestamp count.
    sample_count += count;
  }
};

} // namespace

std::unique_ptr<radio_zmq_tx_channel>
ocudu::create_radio_zmq_tx_channel(void*                                            zmq_context,
                                   const radio_zmq_tx_channel::channel_description& config,
                                   radio_event_notifier&                            notification_handler,
                                   task_executor&                                   async_executor)
{
  // The default format keeps the complex float representation understood by the GNU Radio ZMQ blocks.
  if (config.otw_format == radio_configuration::over_the_wire_format::SC16) {
    return std::make_unique<radio_zmq_tx_channel_impl<ci16_t>>(
        zmq_context, config, notification_handler, async_executor);
  }
  return std::make_unique<radio_zmq_tx_channel_impl<cf_t>>(zmq_context, config, notification_handler, async_executor);
}
