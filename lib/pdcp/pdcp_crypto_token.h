// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#pragma once

#include "ocudu/ocudulog/ocudulog.h"
#include "ocudu/support/async/manual_event.h"
#include "ocudu/support/executors/task_executor.h"
#include "ocudu/support/ocudu_assert.h"
#include <thread>

namespace ocudu {

class pdcp_crypto_token_manager
{
public:
  explicit pdcp_crypto_token_manager(task_executor& ue_ctrl_executor_) :
    logger(ocudulog::fetch_basic_logger("PDCP")), ue_ctrl_executor(ue_ctrl_executor_)
  {
  }

  manual_event_flag& get_awaitable() { return pending_crypto; }

  void start()
  {
    pending_crypto.reset();
    increment_token();
  }

  void stop() { return_token(); }

private:
  void increment_token() { tokens.fetch_add(1, std::memory_order_relaxed); }

  void return_token()
  {
    uint32_t prev_token = tokens.fetch_sub(1, std::memory_order_relaxed);
    ocudu_assert(prev_token != UINT32_MAX,
                 "Error counting crypto tokens. There are less tokens available then the ones granted.");

    // If there is one less token than the ones granted, the stop() has been called,
    // and all tokens have been returned.
    if (prev_token == 0) {
      set_once();
    }
  }

  void set_once()
  {
    // Dispatch pending_crypto.set() onto the UE control strand so it is never called concurrently
    // with the coroutine awaiting it. manual_event_flag::state is non-atomic, so both
    // await_suspend and set/flush must run on the same thread.
    while (not ue_ctrl_executor.defer([this]() { pending_crypto.set(); })) {
      // Note: This set cannot fail. Keep trying.
      logger.warning("Failed to dispatch setting of pending crypto flag. Cause: Task queue is full. Retrying...");
      std::this_thread::sleep_for(std::chrono::microseconds{10});
    }
  }

  ocudulog::basic_logger& logger;

  task_executor&    ue_ctrl_executor;
  manual_event_flag pending_crypto;

  std::atomic<uint32_t> tokens = 0;

  friend class pdcp_crypto_token;
};

class pdcp_crypto_token
{
public:
  pdcp_crypto_token(pdcp_crypto_token_manager& mngr_) : mngr(mngr_) { mngr.increment_token(); }

  ~pdcp_crypto_token()
  {
    if (not was_moved) {
      mngr.return_token();
    }
  }

  pdcp_crypto_token(pdcp_crypto_token&& obj) noexcept : mngr(obj.mngr) { obj.was_moved = true; }
  pdcp_crypto_token& operator=(pdcp_crypto_token&&)      = delete;
  pdcp_crypto_token(const pdcp_crypto_token&)            = delete;
  pdcp_crypto_token& operator=(const pdcp_crypto_token&) = delete;

private:
  bool                       was_moved = false;
  pdcp_crypto_token_manager& mngr;
};

} // namespace ocudu
