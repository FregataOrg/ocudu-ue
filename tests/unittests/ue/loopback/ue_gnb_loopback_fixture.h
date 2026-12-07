// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#pragma once

#include "tests/test_doubles/ue/ue_gnb_loopback.h"
#include "tests/test_doubles/ue/ue_test_fixture.h"
#include "tests/test_doubles/utils/test_rng.h"

namespace ocudu::oue {

class ue_gnb_loopback_fixture : public ue_deterministic_test, protected ue_gnb_loopback
{
protected:
  ue_gnb_loopback_fixture() : ue_gnb_loopback(timers, rt_worker, ctrl_worker)
  {
    add_worker(crypto_worker);
    add_worker(low_prio_worker);
  }

  ~ue_gnb_loopback_fixture() override { stop_workers(); }

  /// Creates matching bearers and attaches the simulated link.
  void set_up_bearers(const loopback_bearer_config& bearer,
                      const loopback_link_config&   link_config = {.loss_seed = test_rng::seed()})
  {
    const pdcp_config ue_pdcp_cfg  = make_ue_pdcp_config(bearer);
    const pdcp_config gnb_pdcp_cfg = make_gnb_pdcp_config(bearer);
    const rlc_config  rlc_cfg      = make_rlc_config(bearer);
    ASSERT_NO_FATAL_FAILURE(create_and_connect_bearers(bearer, ue_pdcp_cfg, gnb_pdcp_cfg, rlc_cfg));
    configure_security_both_sides(make_default_security_config(bearer), bearer);
    link.emplace(*ue.rlc, *gnb.rlc, link_config);
  }

  void create_and_connect_bearers(const loopback_bearer_config& bearer,
                                  const pdcp_config&            ue_pdcp_cfg,
                                  const pdcp_config&            gnb_pdcp_cfg,
                                  const rlc_config&             rlc_cfg)
  {
    ASSERT_TRUE(ue_gnb_loopback::create_and_connect_bearers(bearer, ue_pdcp_cfg, gnb_pdcp_cfg, rlc_cfg));
  }

  void configure_security_both_sides(const security::sec_128_as_config& sec_cfg, const loopback_bearer_config& bearer)
  {
    ASSERT_TRUE(ue_gnb_loopback::configure_security_both_sides(sec_cfg, bearer));
  }

  void TearDown() override
  {
    link.reset();
    run_pending();
    EXPECT_TRUE(stop_bearers());
    // RLC stop also schedules timer cleanup on the lower-layer worker.
    run_pending();
    EXPECT_TRUE(workers_idle());
    for (auto* endpoint : {&ue, &gnb}) {
      endpoint->pdcp.reset();
      endpoint->rlc.reset();
    }
    ue_deterministic_test::TearDown();
  }

  void on_tick() override
  {
    if (link.has_value()) {
      run_pending();
      link->pump(link_direction::ul);
      run_pending();
      link->pump(link_direction::dl);
      run_pending();
    }
  }
};

} // namespace ocudu::oue
