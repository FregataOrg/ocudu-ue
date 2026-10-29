// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "ocudu/fapi_adaptor/p5_compat/p5_cell_state_machine.h"
#include "ocudu/fapi/p5/p5_tlv_tags.h"

using namespace ocudu;
using namespace fapi_adaptor;

const char* ocudu::fapi_adaptor::to_string(p5_cell_state state)
{
  switch (state) {
    case p5_cell_state::idle:
      return "idle";
    case p5_cell_state::configured:
      return "configured";
    case p5_cell_state::running:
      return "running";
  }

  return "invalid";
}

fapi::error_code_id p5_cell_state_machine::admit_param_request() const
{
  return (state == p5_cell_state::running) ? fapi::error_code_id::msg_invalid_state : fapi::error_code_id::msg_ok;
}

void p5_cell_state_machine::admit_config_request(const fapi::config_request& request,
                                                 fapi::config_response&      response) const
{
  // The cell configuration establishes the carrier. A running cell cannot change it without being stopped first.
  if (request.cell_cfg.has_value() && (state == p5_cell_state::running)) {
    response.idle_only_tlvs.push_back(to_value(fapi::config_tlv_tag::phy_cell_id));
    response.idle_only_tlvs.push_back(to_value(fapi::config_tlv_tag::dl_bandwidth));
  }

  // An idle cell has no carrier yet, so the configuration must establish one.
  if (!request.cell_cfg.has_value() && (state == p5_cell_state::idle)) {
    response.missing_tlvs.push_back(to_value(fapi::config_tlv_tag::phy_cell_id));
    response.missing_tlvs.push_back(to_value(fapi::config_tlv_tag::dl_bandwidth));
  }

  // The whole table establishes the static entries of the index space, which a running cell cannot move.
  if (request.pm_table.has_value() && (state == p5_cell_state::running)) {
    response.idle_only_tlvs.push_back(to_value(fapi::config_tlv_tag::precoding_table));
  }

  // The activation slot only applies to the minor reconfiguration procedure, as per SCF-222 Section 2.1.5.
  if (request.activation.has_value() && (state != p5_cell_state::running)) {
    response.invalid_or_unsupported_tlvs.push_back(to_value(fapi::config_tlv_tag::sfn_slot));
  }

  bool admitted = response.invalid_or_unsupported_tlvs.empty() && response.idle_only_tlvs.empty() &&
                  response.running_only_tlvs.empty() && response.missing_tlvs.empty();

  response.error_code = admitted ? fapi::error_code_id::msg_ok : fapi::error_code_id::msg_invalid_config;
}

void p5_cell_state_machine::on_config_applied()
{
  if (state == p5_cell_state::idle) {
    state = p5_cell_state::configured;
  }
}

bool p5_cell_state_machine::admit_start_request()
{
  if (state != p5_cell_state::configured) {
    return false;
  }

  state = p5_cell_state::running;

  return true;
}

bool p5_cell_state_machine::admit_stop_request()
{
  if (state != p5_cell_state::running) {
    return false;
  }

  state = p5_cell_state::configured;

  return true;
}
