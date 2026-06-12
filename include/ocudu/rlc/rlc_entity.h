// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/adt/unique_function.h"
#include "ocudu/rlc/rlc_metrics.h"
#include "ocudu/rlc/rlc_rx.h"
#include "ocudu/rlc/rlc_tx.h"

namespace ocudu {

/// Class used to interface with an RLC entity.
/// It will contain getters for the TX and RX entities interfaces.
class rlc_entity
{
public:
  rlc_entity()                             = default;
  virtual ~rlc_entity()                    = default;
  rlc_entity(const rlc_entity&)            = delete;
  rlc_entity& operator=(const rlc_entity&) = delete;
  rlc_entity(rlc_entity&&)                 = delete;
  rlc_entity& operator=(rlc_entity&&)      = delete;

  /// \brief Stops all internal timers.
  ///
  /// This function is inteded to be called upon removal of the bearer before destroying it.
  /// It stops all timers with handlers that may delegate tasks to another executor that could face a deleted object at
  /// a later execution time.
  /// Before this function is called, the adjacent layers should already be disconnected so that no timer is restarted.
  ///
  /// Note: This function shall only be called from ue_executor.
  virtual void stop() = 0;

  /// \brief Requests a one-shot notification for when the TX buffer becomes empty, i.e. all pending PDUs (including a
  /// pending STATUS PDU) have been handed over to the lower layers.
  ///
  /// This is used during bearer teardown to flush a pending RLC AM STATUS PDU (e.g. the ACK for the last received
  /// uplink) before the bearer is disconnected and removed. If the TX buffer is already empty, or the entity has
  /// nothing to flush (RLC UM/TM), the callback is invoked right away. The callback is invoked exactly once and may run
  /// from an internal RLC executor, so it must be thread-safe.
  virtual void request_tx_buffer_empty_notification(unique_task callback) = 0;

  virtual rlc_tx_upper_layer_data_interface* get_tx_upper_layer_data_interface() = 0;
  virtual rlc_tx_lower_layer_interface*      get_tx_lower_layer_interface()      = 0;
  virtual rlc_rx_lower_layer_interface*      get_rx_lower_layer_interface()      = 0;
  virtual rlc_metrics                        get_metrics()                       = 0;
};

} // namespace ocudu
