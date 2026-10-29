// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "mac_fapi_p5_configure_cell_procedure.h"
#include "p5_transaction_outcome_manager.h"
#include "ocudu/fapi/p5/p5_requests_gateway.h"
#include "ocudu/support/async/execute_on_blocking.h"

using namespace ocudu;
using namespace fapi_adaptor;

static fapi::config_request generate_config_request(const fapi::cell_configuration&     cell_cfg,
                                                    const fapi::precoding_matrix_table* pm_table)
{
  fapi::config_request request;
  request.cell_cfg = cell_cfg;

  if (pm_table != nullptr) {
    request.pm_table = *pm_table;
  }

  return request;
}

mac_fapi_configure_cell_procedure::mac_fapi_configure_cell_procedure(
    const mac_fapi_configure_cell_procedure_config&       config,
    const mac_fapi_configure_cell_procedure_dependencies& dependencies) :
  param_req(),
  config_req(generate_config_request(config.cell_cfg, config.pm_table)),
  timeout(config.timeout),
  logger(dependencies.logger),
  p5_gateway(dependencies.p5_gateway),
  transaction_manager(dependencies.transaction_manager),
  mac_ctrl_executor(dependencies.mac_ctrl_executor),
  fapi_ctrl_executor(dependencies.fapi_ctrl_executor),
  timers(dependencies.timers)
{
}

void mac_fapi_configure_cell_procedure::operator()(coro_context<async_task<bool>>& ctx)
{
  CORO_BEGIN(ctx);

  // Switch to respective FAPI control executor context.
  CORO_AWAIT(defer_on_blocking(fapi_ctrl_executor, timers));

  // Configure the transaction.
  transaction_param.subscribe_to(transaction_manager.param_response_outcome, timeout);

  p5_gateway.send_param_request(param_req);

  CORO_AWAIT(transaction_param);

  // Failure for some reason. Return.
  if (!handle_param_transaction_result()) {
    // Switch back to MAC control executor context.
    CORO_AWAIT(defer_on_blocking(mac_ctrl_executor, timers));

    CORO_EARLY_RETURN(false);
  }

  transaction_config.subscribe_to(transaction_manager.config_response_outcome, timeout);

  p5_gateway.send_config_request(config_req);

  CORO_AWAIT(transaction_config);

  // Failure for some reason. Return.
  if (!handle_config_transaction_result()) {
    // Switch back to MAC control executor context.
    CORO_AWAIT(defer_on_blocking(mac_ctrl_executor, timers));

    CORO_EARLY_RETURN(false);
  }

  // Switch back to MAC control executor context.
  CORO_AWAIT(defer_on_blocking(mac_ctrl_executor, timers));

  CORO_RETURN(true);
}

bool mac_fapi_configure_cell_procedure::handle_param_transaction_result()
{
  if (transaction_param.successful()) {
    if (!transaction_param.response()) {
      logger.warning("PARAM.response contains error code");
    }
    return transaction_param.response();
  }

  if (transaction_param.failed()) {
    logger.warning("PARAM.request failed");
  } else {
    logger.warning("PARAM.request timeout");
  }

  return false;
}

bool mac_fapi_configure_cell_procedure::handle_config_transaction_result()
{
  if (transaction_config.successful()) {
    if (!transaction_config.response()) {
      logger.warning("CONFIG.response contains error code");
    }
    return transaction_config.response();
  }

  if (transaction_config.failed()) {
    logger.warning("CONFIG.request failed");
  } else {
    logger.warning("CONFIG.request timeout");
  }

  return false;
}
