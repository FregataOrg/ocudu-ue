// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "rlc_am_pdu.h"

namespace ocudu {

/// Provides access to status functions of the RLC RX AM entity.
/// The RLC TX AM entity uses this class to get status PDUs for transmission to lower layers.
class rlc_rx_am_status_provider
{
public:
  virtual ~rlc_rx_am_status_provider() = default;

  /// \brief Gets a reference to the latest status report and starts the t-StatusProhibit timer.
  ///
  /// The returned reference stays valid until the next call of this function or the destruction of the RLC RX entity.
  /// \return The latest status report
  virtual rlc_am_status_pdu& get_status_pdu() = 0;
};

/// This interface represents the status PDU entry point of a RLC TX AM entity.
/// The RLC RX AM entity uses this class to forward received status PDUs to the RLC TX AM entity
class rlc_tx_am_status_handler
{
public:
  virtual ~rlc_tx_am_status_handler() = default;

  /// \brief Status PDU handler for TX entity
  /// \param status The status PDU to be processed by the RLC TX AM entity
  virtual void on_status_pdu(rlc_am_status_pdu status) = 0;
};

/// This interface represents the RLC TX AM entity that the RLC RX AM must notify to inform the RLC TX AM entity that a
/// status report is triggered (either by timeout or by request of the other peer) or its size has changed (e.g. further
/// PDUs have been received)
class rlc_tx_am_status_notifier
{
public:
  virtual ~rlc_tx_am_status_notifier() = default;

  /// \brief Informs the TX entity that a status report is triggered or its size has changed, so that the buffer status
  /// report needs to be updated.
  /// \param status_pdu_len Packed size of the pending status PDU in bytes.
  virtual void on_status_report_changed(uint32_t status_pdu_len) = 0;
};

} // namespace ocudu
