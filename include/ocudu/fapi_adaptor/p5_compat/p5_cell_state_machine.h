// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "ocudu/fapi/p5/p5_messages.h"
#include <cstdint>

namespace ocudu {
namespace fapi_adaptor {

/// Cell states of the P5 lifecycle, as per SCF-222 Section 2.1.
enum class p5_cell_state : uint8_t { idle, configured, running };

/// Returns the name of the given cell state.
const char* to_string(p5_cell_state state);

/// \brief Cell state machine of the P5 message exchanges.
///
/// Holds the P5 state of one cell and admits the requests that the state allows, as per SCF-222 Table 2.1.1.1-1 and
/// Section 2.1.5. A PHY that implements the state machine itself does not need this class. A PHY that does not lets
/// the adaptor hold the state on its behalf, so that the layer 2 observes the exchanges the specification defines.
class p5_cell_state_machine
{
public:
  /// Returns the current cell state.
  p5_cell_state get_state() const { return state; }

  /// \brief Returns the error code that a PARAM.request receives in the current state.
  ///
  /// Capabilities are only reported while the cell is idle or configured, as per SCF-222 Table 2.1.1.1-1.
  fapi::error_code_id admit_param_request() const;

  /// \brief Reports the fields of the given request that the current state does not admit.
  ///
  /// Fills the TLV tag lists of the response and sets its error code. Leaves the cell state unchanged. Individual
  /// precoding matrices are admitted in every state, because they address one index each. The index itself is
  /// checked by the holder of the table.
  void admit_config_request(const fapi::config_request& request, fapi::config_response& response) const;

  /// Moves the cell out of the idle state after a configuration that the PHY accepted.
  void on_config_applied();

  /// Returns true and moves the cell to the running state if a START.request is admitted.
  bool admit_start_request();

  /// Returns true and moves the cell to the configured state if a STOP.request is admitted.
  bool admit_stop_request();

private:
  p5_cell_state state = p5_cell_state::idle;
};

} // namespace fapi_adaptor
} // namespace ocudu
