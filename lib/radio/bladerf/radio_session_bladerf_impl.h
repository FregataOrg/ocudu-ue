// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "radio_bladerf_baseband_gateway.h"
#include "ocudu/radio/capabilities/radio_rx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_rx_gain_control.h"
#include "ocudu/radio/capabilities/radio_tx_frequency_control.h"
#include "ocudu/radio/capabilities/radio_tx_gain_control.h"
#include "ocudu/radio/radio_session.h"
#include <atomic>
#include <memory>
#include <mutex>

namespace ocudu {

/// Radio session based on a single bladeRF device.
class radio_session_bladerf_impl : public radio_session,
                                   private radio_capabilities_registry,
                                   private radio_tx_gain_control,
                                   private radio_rx_gain_control,
                                   private radio_tx_frequency_control,
                                   private radio_rx_frequency_control
{
public:
  /// Opens and configures the device. See \ref is_successful for the outcome.
  radio_session_bladerf_impl(const radio_configuration::radio& config, radio_event_notifier& notifier);

  /// Disables the device streams and closes the device.
  ~radio_session_bladerf_impl() override;

  /// Returns true if the device was opened and configured successfully.
  bool is_successful() const { return state.load() != states::UNINITIALIZED; }

  // See the radio_session interface for documentation.
  radio_capabilities_registry& get_capabilities_registry() override { return *this; }

  // See the radio_session interface for documentation.
  baseband_gateway& get_baseband_gateway(unsigned stream_id) override
  {
    ocudu_assert(stream_id == 0, "Invalid stream identifier {}. The bladeRF radio has a single stream.", stream_id);
    return *gateway;
  }

  // See the radio_session interface for documentation.
  baseband_gateway_timestamp read_current_time() override;

  // See the radio_session interface for documentation.
  void start(baseband_gateway_timestamp init_time) override;

  // See the radio_session interface for documentation.
  void stop() override;

private:
  /// Session states.
  enum class states { UNINITIALIZED, SUCCESSFUL_INIT, STOP };

  /// Configures sampling rate, bandwidth, frequency and gain of the channels of a direction.
  bool configure_direction(const radio_configuration::stream& stream, double srate_Hz, bool is_tx);

  /// Enables or disables the streaming of all the configured channels.
  bool enable_channels(bool enable);

  // See the radio_tx_gain_control interface for documentation.
  bool set_tx_gain(unsigned port_idx, double gain_dB) override;

  // See the radio_rx_gain_control interface for documentation.
  bool set_rx_gain(unsigned port_idx, double gain_dB) override;

  // See the radio_tx_frequency_control interface for documentation.
  bool set_tx_freq(unsigned stream_id, double center_freq_Hz) override;

  // See the radio_rx_frequency_control interface for documentation.
  bool set_rx_freq(unsigned stream_id, double center_freq_Hz) override;

  // See the radio_capabilities_registry interface for documentation.
  void* query(radio_capability_key key) override
  {
    if (key == get_radio_capability_key<radio_tx_gain_control>()) {
      return static_cast<radio_tx_gain_control*>(this);
    }
    if (key == get_radio_capability_key<radio_rx_gain_control>()) {
      return static_cast<radio_rx_gain_control*>(this);
    }
    if (key == get_radio_capability_key<radio_tx_frequency_control>()) {
      return static_cast<radio_tx_frequency_control*>(this);
    }
    if (key == get_radio_capability_key<radio_rx_frequency_control>()) {
      return static_cast<radio_rx_frequency_control*>(this);
    }
    return nullptr;
  }

  /// Current session state.
  std::atomic<states> state = states::UNINITIALIZED;
  /// Open device, or \c nullptr.
  struct bladerf* device = nullptr;
  /// Number of transmit channels.
  unsigned nof_tx_channels = 0;
  /// Number of receive channels.
  unsigned nof_rx_channels = 0;
  /// Whether the device channels are enabled.
  bool channels_enabled = false;
  /// Serializes the control plane calls.
  std::mutex control_mutex;
  /// Baseband gateway.
  std::unique_ptr<radio_bladerf_baseband_gateway> gateway;
};

} // namespace ocudu
