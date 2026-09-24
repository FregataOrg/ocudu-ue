// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

/// \file
/// \brief Unit tests for the configured_grant_scheduler. Verifies that the scheduler correctly places periodic
/// CG PUSCH grants in the right slots, and that the scheduler output (symbols, RBs, RNTI) matches the CG
/// configuration.

#include "tests/test_doubles/scheduler/cell_config_builder_profiles.h"
#include "tests/test_doubles/scheduler/scheduler_config_helper.h"
#include "tests/test_doubles/scheduler/scheduler_result_finder.h"
#include "tests/test_doubles/scheduler/scheduler_test_message_validators.h"
#include "tests/test_doubles/utils/test_rng_seed.h"
#include "tests/unittests/scheduler/test_utils/result_test_helpers.h"
#include "tests/unittests/scheduler/test_utils/scheduler_test_simulator.h"
#include "ocudu/ran/configured_grant/cg_configuration.h"
#include "ocudu/ran/du_types.h"
#include "ocudu/ran/logical_channel/lcid.h"
#include "ocudu/ran/resource_allocation/resource_allocation_frequency.h"
#include "ocudu/scheduler/config/cg_builder_params.h"
#include "ocudu/scheduler/resource_grid_util.h"
#include <gtest/gtest.h>
#include <limits>

using namespace ocudu;

namespace {
/// Helper struct that holds parameters for a single CG test scenario.
struct cg_test_params {
  cg_configuration::periodicity_t periodicity    = cg_configuration::periodicity_t::sl40;
  unsigned                        period_slots   = 40;
  unsigned                        mcs            = 5;
  unsigned                        nof_harq_procs = 4;
  /// When false, the cell is built without CG configured at cell level, so the CG scheduler is not instantiated.
  bool cell_cg_enabled = true;
  /// Select Type 2 CG, which requires DCI activation before any CG PUSCH is scheduled.
  bool type2 = false;
  /// When true, the UE-dedicated SearchSpace is left monitoring DCI formats 0_1/1_1, so that the Type 2 activation is
  /// sent as a DCI format 0_1 instead of 0_0.
  bool type2_dci_f0_1 = false;
};

/// Default CG VRB allocation set by the config factory (see make_default_cg_config() in
/// serving_cell_config_factory.cpp): start_vrb=10, length_vrb=10. The CG resource manager, which would overwrite these
/// values, is not part of the scheduler config path exercised by this test.
constexpr unsigned default_cg_start_vrb = 10;
constexpr unsigned default_cg_nof_rbs   = 10;

struct cg_duplex_test_params {
  std::string                            name;
  std::optional<tdd_ul_dl_config_common> tdd_pattern;
};

/// Formatter for duplex test params, used by gtest. Avoids the fallback raw-byte printer, which reads
/// uninitialized padding bytes.
void PrintTo(const cg_duplex_test_params& value, ::std::ostream* os)
{
  *os << value.name;
}

/// Builds cell_config_builder_params from duplex test params.
static cell_config_builder_params make_cell_builder_params(const cg_duplex_test_params& p)
{
  auto params = cell_config_builder_profiles::create(p.tdd_pattern.has_value() ? duplex_mode::TDD : duplex_mode::FDD);
  if (p.tdd_pattern.has_value()) {
    params.tdd_ul_dl_cfg_common = p.tdd_pattern.value();
  }
  return params;
}

/// Base class for all configured_grant_scheduler tests. Provides cell + UE setup with CG enabled and
/// helper methods to find CG grants in the scheduler output.
/// \note Kept with internal linkage: configured_grant_scheduler_test.cpp defines a class with the same name and a
/// different body, and both translation units are linked into the same test binary.
class configured_grant_scheduler_test : public scheduler_test_simulator, public ::testing::Test
{
protected:
  static constexpr rnti_t ue_crnti = to_rnti(0x4601);
  /// CS-RNTI assigned to the test UE. Matches the temporary value used in configured_grant_type1_rrm.cpp.
  static constexpr rnti_t cs_rnti = to_rnti(0xe0ef);

  cg_test_params                           cg_params;
  sched_cell_configuration_request_message cell_req;
  unsigned                                 default_cg_offset_;

  explicit configured_grant_scheduler_test(const cg_test_params&             params_        = {},
                                           const cell_config_builder_params& builder_params = {},
                                           unsigned                          default_offset = 0) :
    scheduler_test_simulator(/*tx_rx_delay=*/4, builder_params.scs_common),
    cg_params(params_),
    default_cg_offset_(default_offset)
  {
    cell_req = sched_config_helper::make_default_sched_cell_configuration_request(builder_params);
    if (cg_params.cell_cg_enabled) {
      cell_req.ran.init_bwp.cg_cfg = cg_builder_params{
          .periodicity        = cg_params.periodicity,
          .type2              = cg_params.type2,
          .mcs                = cg_params.mcs,
          .nof_harq_processes = cg_params.nof_harq_procs,
      };
      if (cg_params.type2 and not cg_params.type2_dci_f0_1) {
        cell_req.ran.init_bwp.pdcch_cfg->search_spaces[0].set_non_ss0_monitored_dci_formats(
            search_space_configuration::ue_specific_dci_format::f0_0_and_f1_0);
      }
    }
    add_cell(cell_req);
  }

  /// Adds the test UE to the scheduler with CG configuration.
  /// CG is applied via a reconfiguration (not at creation) to match the DRB-gated CG production flow,
  /// where add_reconf_ue() is the sole entry point for CG scheduler setup.
  void add_cg_ue(du_ue_index_t           ue_idx         = to_du_ue_index(0),
                 std::optional<unsigned> cg_slot_offset = std::nullopt,
                 rnti_t                  crnti          = ue_crnti,
                 rnti_t                  cs_rnti_val    = cs_rnti,
                 std::optional<unsigned> cg_start_vrb   = std::nullopt)
  {
    auto ue_req     = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran);
    ue_req.ue_index = ue_idx;
    ue_req.crnti    = crnti;
    ASSERT_TRUE(ue_req.cfg.cells.has_value() and not ue_req.cfg.cells->empty());
    auto& ue_cell = ue_req.cfg.cells->front();
    ASSERT_TRUE(ue_cell.serv_cell_cfg.ul_config.has_value());
    ASSERT_TRUE(ue_cell.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.has_value());
    ue_cell.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg->rrc_configured_ul_grant_cfg->time_domain_offset =
        cg_slot_offset.value_or(default_cg_offset_);
    if (cg_start_vrb.has_value()) {
      auto& freq = std::get<ra_frequency_type1_configuration>(
          ue_cell.serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg->rrc_configured_ul_grant_cfg->freq_domain_res);
      freq.start_vrb = cg_start_vrb.value();
    }

    // Step 1: Create the UE without CG — add_reconf_ue() is the sole CG entry point, so CG setup
    // is deferred to the reconfiguration below. Wait for the creation event to be processed before
    // issuing the reconfiguration, since handle_ue_reconfiguration_request requires the UE to exist.
    auto ue_req_no_cg = ue_req;
    ue_req_no_cg.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.reset();
    add_ue(ue_req_no_cg, /*wait_notification=*/true);

    // Step 2: Reconfigure to install the CG config, which triggers add_reconf_ue() in the scheduler.
    sched_ue_reconfiguration_message reconf;
    reconf.ue_index = ue_idx;
    reconf.crnti    = crnti;
    reconf.cfg      = ue_req.cfg;
    reconf.cs_rnti  = cs_rnti_val;
    sched->handle_ue_reconfiguration_request(reconf);

    // Step 3: Confirm the UE applied the new config, so it exits the pending_reconf state. Otherwise, the UE stays in
    // fallback, where HARQ-ACKs are never allocated on CG slots (the UE might not have applied the CG config yet).
    sched->handle_ue_config_applied(ue_idx);
  }

  /// Advances the scheduler until a CG PUSCH for \c search_rnti is seen in the output, or \c max_slots is exhausted.
  const ul_sched_info* run_until_next_cg_pusch(unsigned max_slots = 0, rnti_t search_rnti = cs_rnti)
  {
    if (max_slots == 0) {
      // The CG PUSCH is booked max_ul_slot_alloc_delay slots ahead, so the first grant appears in last_sched_result()
      // max_ul_slot_alloc_delay + (period - 1) steps after UE creation. Add extra margin for safety.
      constexpr unsigned ul_delay = get_max_slot_ul_alloc_delay(/*ntn_cs_koffset=*/0);
      max_slots                   = ul_delay + cg_params.period_slots + 20;
    }
    for (unsigned i = 0; i != max_slots; ++i) {
      run_slot();
      const ul_sched_info* grant = find_ue_pusch(search_rnti, *last_sched_result());
      if (grant != nullptr) {
        return grant;
      }
    }
    return nullptr;
  }

  /// Sends a UE reconfiguration with modified CG parameters.
  void reconf_cg(std::optional<cg_configuration::periodicity_t> new_periodicity = std::nullopt,
                 std::optional<unsigned>                        new_offset      = std::nullopt,
                 std::optional<unsigned>                        new_mcs         = std::nullopt)
  {
    auto ue_req     = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran);
    ue_req.ue_index = to_du_ue_index(0);
    ue_req.crnti    = ue_crnti;
    auto& cg_cfg    = ue_req.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.value();

    if (new_periodicity.has_value()) {
      cg_cfg.periodicity = new_periodicity.value();
    }
    if (new_mcs.has_value()) {
      cg_cfg.rrc_configured_ul_grant_cfg->mcs = new_mcs.value();
    }
    cg_cfg.rrc_configured_ul_grant_cfg->time_domain_offset = new_offset.value_or(default_cg_offset_);

    sched_ue_reconfiguration_message reconf;
    reconf.ue_index = to_du_ue_index(0);
    reconf.crnti    = ue_crnti;
    reconf.cfg      = ue_req.cfg;
    reconf.cs_rnti  = cs_rnti;
    sched->handle_ue_reconfiguration_request(reconf);

    // Confirm the UE applied the new config, so it exits the pending_reconf state (see add_cg_ue()).
    sched->handle_ue_config_applied(to_du_ue_index(0));
  }

  /// Sends a UE reconfiguration that removes the CG configuration (cg_cfg reset to nullopt).
  void remove_cg_via_reconfig() const
  {
    auto ue_req     = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran);
    ue_req.ue_index = to_du_ue_index(0);
    ue_req.crnti    = ue_crnti;
    ue_req.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.reset();

    sched_ue_reconfiguration_message reconf;
    reconf.ue_index = to_du_ue_index(0);
    reconf.crnti    = ue_crnti;
    reconf.cfg      = ue_req.cfg;
    reconf.cs_rnti  = cs_rnti;
    sched->handle_ue_reconfiguration_request(reconf);
  }

  /// Sends a CRC indication for a CG PUSCH grant with the given CRC result and SINR.
  void send_cg_crc(const ul_sched_info& grant, slot_point pusch_slot, bool crc_ok, std::optional<float> sinr_dB) const
  {
    ul_crc_indication crc_ind;
    crc_ind.cell_index = to_du_cell_index(0);
    crc_ind.sl_rx      = pusch_slot;
    ul_crc_pdu_indication pdu{};
    pdu.rnti           = grant.pusch_cfg.rnti;
    pdu.ue_index       = grant.context.ue_index;
    pdu.harq_id        = grant.pusch_cfg.harq_id;
    pdu.tb_crc_success = crc_ok;
    pdu.ul_sinr_dB     = sinr_dB;
    crc_ind.crcs.push_back(pdu);
    sched->handle_crc_indication(crc_ind);
  }

  /// \brief Adds a UE with a Type 2 CG configuration.
  ///
  /// Unlike add_cg_ue(), no RRC-ConfiguredUplinkGrant is touched: with Type 2 the grant parameters are only known once
  /// the activation DCI is sent. As in the Type 1 flow, CG is applied via a reconfiguration, since add_reconf_ue() is
  /// the sole entry point for CG scheduler setup.
  ///
  /// \param notify_config_applied When true, the configuration-applied indication is sent, which is what makes the
  /// scheduler consider the UE ready for Type 2 activation (notify_ue_ready_for_activation()).
  void add_type2_cg_ue(bool notify_config_applied, du_ue_index_t ue_idx = to_du_ue_index(0), rnti_t crnti = ue_crnti)
  {
    auto ue_req     = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran);
    ue_req.ue_index = ue_idx;
    ue_req.crnti    = crnti;
    ASSERT_TRUE(ue_req.cfg.cells.has_value() and not ue_req.cfg.cells->empty());
    ASSERT_TRUE(ue_req.cfg.cells->front().serv_cell_cfg.ul_config.has_value());
    ASSERT_TRUE(ue_req.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.has_value());

    // Step 1: create the UE without CG, so that CG setup goes through the reconfiguration below.
    auto ue_req_no_cg = ue_req;
    ue_req_no_cg.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.reset();
    add_ue(ue_req_no_cg, /*wait_notification=*/true);

    // Step 2: reconfigure to install the CG config, which triggers add_reconf_ue() in the scheduler.
    sched_ue_reconfiguration_message reconf;
    reconf.ue_index = ue_idx;
    reconf.crnti    = crnti;
    reconf.cfg      = ue_req.cfg;
    reconf.cs_rnti  = cs_rnti;
    sched->handle_ue_reconfiguration_request(reconf);

    if (notify_config_applied) {
      sched->handle_ue_config_applied(ue_idx);
    }
  }

  /// \brief Advances the scheduler until an UL PDCCH for \c search_rnti shows up in the output.
  ///
  /// \return The slot the PDCCH was found in, or an invalid slot_point if \c max_slots was exhausted.
  /// \note The CG Type 2 activation DCI is addressed to the CS-RNTI, as per TS 38.213, Section 10.2, so searching
  /// for that RNTI already isolates it from any dynamic grant addressed to the C-RNTI.
  slot_point run_until_next_ul_pdcch(unsigned max_slots, rnti_t search_rnti = cs_rnti)
  {
    for (unsigned i = 0; i != max_slots; ++i) {
      run_slot();
      if (find_ue_ul_pdcch(search_rnti) != nullptr) {
        return last_result_slot();
      }
    }
    return {};
  }

  /// Sends the CG activation confirmation, which takes the UE out of the scheduler's pending-activation list and
  /// stops the activation from being retried.
  void confirm_cg_activation(du_ue_index_t ue_idx = to_du_ue_index(0), rnti_t crnti = ue_crnti) const
  {
    cg_confirmation_indication_message cg_conf{};
    cg_conf.cell_index = to_du_cell_index(0);
    cg_conf.ue_index   = ue_idx;
    cg_conf.rnti       = crnti;
    cg_conf.slot_rx    = last_result_slot();
    sched->handle_cg_confirmation_message(cg_conf);
  }

  /// \brief Reports UL pending bytes for the test UE.
  ///
  /// The scheduler only records a CRC expectation for a CG occasion when the UE actually has UL data to send, so
  /// missed-activation detection makes no progress without this. A single report is enough: CG PUSCH allocations
  /// deliberately leave the logical channel buffers untouched (see allocate_cg_opportunity()), so the pending bytes
  /// persist across occasions.
  void push_ul_data(rnti_t crnti = ue_crnti, du_ue_index_t ue_idx = to_du_ue_index(0))
  {
    push_bsr(ul_bsr_indication_message{
        to_du_cell_index(0), ue_idx, crnti, bsr_format::SHORT_BSR, {{uint_to_lcg_id(0), 200}}});
  }

  /// Removes the UE and runs slots until the scheduler confirms the removal, so that the UE index can be reused.
  void rem_ue_and_wait(du_ue_index_t ue_idx = to_du_ue_index(0))
  {
    schedule_task(launch_rem_ue_task(ue_idx));
    run_until_all_pending_tasks_completion();
  }

  /// Checks that the DCI carried by \c pdcch is a CG Type 2 activation, i.e. that NDI, HARQ process number and RV are
  /// all set to zero, as per TS 38.213, Section 10.2, Table 10.2-1.
  static void assert_is_cg_activation_dci(const pdcch_ul_information& pdcch)
  {
    ASSERT_EQ(pdcch.dci.type(), dci_ul_rnti_config_type::cs_rnti_f0_0);
    const dci_0_0_cs_rnti_configuration& dci = pdcch.dci.as_cs_rnti_f0_0();
    ASSERT_FALSE(dci.new_data_indicator);
    ASSERT_EQ(dci.harq_process_number, 0);
    ASSERT_EQ(dci.redundancy_version, 0);
  }
};

class configured_grant_type2_scheduler_test : public configured_grant_scheduler_test
{
protected:
  configured_grant_type2_scheduler_test() : configured_grant_scheduler_test(cg_test_params{.type2 = true}) {}
};

/// Safety margin, in slots, added on top of the CG period when waiting for a CG event to show up.
constexpr unsigned safety_margin = 20U;

/// Mirrors ue_pending_activation::max_nof_missed_crc_events: the number of CG PUSCH occasions whose expected CRC must
/// go missing before the scheduler gives up on an activation attempt and retries it.
constexpr unsigned nof_missed_crcs_for_release = 5U;
/// Mirrors configured_grant_type2_sched_impl::max_expected_crc_delay: slots the scheduler waits for the CRC of a CG
/// occasion before counting that occasion as missed.
constexpr unsigned max_expected_crc_delay = 50U;

/// \brief Upper bound, in slots, on how long the scheduler takes to detect a missed activation and emit the retry DCI.
///
/// The UE gets one CG occasion per period and each occasion is only counted as missed \c max_expected_crc_delay slots
/// after it elapsed, so the first miss lands one expiry delay in and the rest follow one per period. Rounded up
/// generously: this is only how long a test waits before giving up, so a loose bound costs nothing on the happy path.
static unsigned missed_activation_window(unsigned period_slots)
{
  return max_expected_crc_delay + (nof_missed_crcs_for_release + 2) * period_slots + 2 * safety_margin;
}

/// \brief Lower bound, in slots, on the same detection: the scheduler cannot possibly have seen
/// \c nof_missed_crcs_for_release distinct occasions go by in less than this.
///
/// Used to assert that a retry is driven by accumulated misses and not emitted immediately.
static unsigned min_slots_before_retry(unsigned period_slots)
{
  return (nof_missed_crcs_for_release - 1) * period_slots;
}

TEST_F(configured_grant_type2_scheduler_test, add_reconf_ue_does_not_schedule_cg_before_ue_is_ready)
{
  // Do not send the configuration-applied indication: Type 2 must not allocate a DCI or PUSCH until
  // notify_ue_ready_for_activation() is invoked by that indication.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/false));

  for (unsigned i = 0; i != cg_params.period_slots + safety_margin; ++i) {
    run_slot();
    EXPECT_EQ(find_ue_pusch(cs_rnti, *last_sched_result()), nullptr)
        << "CG PUSCH was scheduled before Type 2 activation";
  }
}

TEST_F(configured_grant_type2_scheduler_test, cg_activation_is_retried_when_ue_does_not_confirm_activation)
{
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));

  // Missed-activation detection counts CG occasions that the UE had data for but produced no CRC, so the UE must have
  // UL data pending for the retry to ever trigger.
  push_ul_data();

  // First activation attempt: the scheduler allocates the DCI that activates the Type 2 CG.
  const slot_point first_pdcch_slot = run_until_next_ul_pdcch(cg_params.period_slots + safety_margin);
  ASSERT_TRUE(first_pdcch_slot.valid()) << "No CG Type 2 activation DCI was allocated";
  ASSERT_NO_FATAL_FAILURE(assert_is_cg_activation_dci(*find_ue_ul_pdcch(cs_rnti)));

  // Neither a confirmation message nor any CRC is sent, so from the scheduler's perspective the UE never gave a sign
  // of having received the activation DCI. Once nof_missed_crcs_for_release occasions have gone by unanswered, the
  // scheduler must release the CG resources it reserved and retry the activation with a new DCI.
  const slot_point second_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  ASSERT_TRUE(second_pdcch_slot.valid())
      << "CG Type 2 activation was not retried after the UE failed to confirm the first activation DCI";
  ASSERT_NO_FATAL_FAILURE(assert_is_cg_activation_dci(*find_ue_ul_pdcch(cs_rnti)));

  // The retry must be driven by accumulated missed CRCs, not emitted right after the first attempt.
  EXPECT_GT(second_pdcch_slot, first_pdcch_slot + static_cast<int>(min_slots_before_retry(cg_params.period_slots)))
      << "CG Type 2 activation was retried before enough CG occasions went unanswered";
}

TEST_F(configured_grant_type2_scheduler_test, cg_activation_retry_is_not_released_again_immediately)
{
  // Regression test: release_ue_activation() used to reset the missed-CRC bookkeeping but not the miss counter, which
  // stayed at its threshold. The next attempt was then torn down on the very next slot, before the UE had any chance
  // to transmit, leaving the UE in an activate/release loop that churned CG resources and the periodic wheel every
  // slot. Each retry must get a full detection window of its own.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  push_ul_data();

  ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
      << "No CG Type 2 activation DCI was allocated";

  const slot_point second_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  ASSERT_TRUE(second_pdcch_slot.valid()) << "CG Type 2 activation was not retried a first time";

  const slot_point third_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  ASSERT_TRUE(third_pdcch_slot.valid()) << "CG Type 2 activation was not retried a second time";
  ASSERT_NO_FATAL_FAILURE(assert_is_cg_activation_dci(*find_ue_ul_pdcch(cs_rnti)));

  EXPECT_GT(third_pdcch_slot, second_pdcch_slot + static_cast<int>(min_slots_before_retry(cg_params.period_slots)))
      << "the retried activation was released again immediately: the missed-CRC counter is not reset per attempt";
}

TEST_F(configured_grant_type2_scheduler_test, ue_reconfiguration_without_cg_is_handled)
{
  // CG is DRB-gated, so a UE is created without it and goes through at least one reconfiguration that still carries no
  // CG config (e.g. the SRB2/DRB setup preceding CG). The CG scheduler must tolerate that: it used to assume every
  // reconfiguration it saw carried a CG config, which brought the gNB down on the first UE that attached.
  auto ue_req     = sched_config_helper::create_default_sched_ue_creation_request(cell_req.ran);
  ue_req.ue_index = to_du_ue_index(0);
  ue_req.crnti    = ue_crnti;
  ASSERT_TRUE(ue_req.cfg.cells.has_value() and not ue_req.cfg.cells->empty());
  ue_req.cfg.cells->front().serv_cell_cfg.ul_config->init_ul_bwp.cg_cfg.reset();
  add_ue(ue_req, /*wait_notification=*/true);

  sched_ue_reconfiguration_message reconf;
  reconf.ue_index = to_du_ue_index(0);
  reconf.crnti    = ue_crnti;
  // Same config as at creation: still no CG.
  reconf.cfg = ue_req.cfg;
  sched->handle_ue_reconfiguration_request(reconf);
  sched->handle_ue_config_applied(to_du_ue_index(0));

  // No CG PUSCH may be scheduled either, since this UE has no CG configured.
  for (unsigned i = 0; i != cg_params.period_slots + safety_margin; ++i) {
    run_slot();
    ASSERT_EQ(find_ue_pusch(cs_rnti, *last_sched_result()), nullptr) << "CG PUSCH scheduled for a UE without CG";
  }
}

TEST_F(configured_grant_type2_scheduler_test, cg_resources_are_returned_to_the_pool_when_ue_is_removed)
{
  // Each activation takes one resource out of the cell-wide Type 2 resource pool, which holds one resource per usable
  // slot offset of the CG period (36 for this cell configuration). rem_ue() must give that resource back: if it does
  // not, every add/activate/remove cycle leaks one and activation silently stops working once the pool runs dry.
  // Looping more times than the pool is deep is what turns such a leak into an observable failure, so nof_cycles must
  // stay comfortably above the pool size.
  constexpr unsigned nof_cycles = 60;

  for (unsigned i = 0; i != nof_cycles; ++i) {
    ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true)) << "cycle=" << i;

    ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
        << "CG Type 2 activation stopped working at cycle=" << i
        << ": the resource pool was likely drained by resources that were not returned on UE removal";

    // Complete the lifecycle the way a real UE would, so the resource is held by an activated UE (rather than one
    // still pending activation) by the time it is removed.
    confirm_cg_activation();
    run_slot();

    rem_ue_and_wait();
  }
}

TEST_F(configured_grant_type2_scheduler_test, config_applied_after_confirmation_does_not_activate_twice)
{
  // A configuration-applied indication can arrive with no CG reconfiguration in between, e.g. for an RRC
  // reconfiguration that leaves the CG untouched. A UE is dropped from the pending-activation list once it confirms its
  // activation, so the CG scheduler must not mistake this for a UE that still needs one: a second activation would
  // leave the UE in the periodic wheel at two offsets, transmitting at twice its configured periodicity, and the
  // resource taken by the first activation would never return to the pool.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
      << "No CG Type 2 activation DCI was allocated";
  confirm_cg_activation();
  run_slot();

  // Measure the steady-state CG PUSCH rate over a few CG periods.
  const unsigned window_slots         = 3 * cg_params.period_slots;
  unsigned       nof_cg_puschs_before = 0;
  for (unsigned i = 0; i != window_slots; ++i) {
    run_slot();
    if (find_ue_pusch(cs_rnti, *last_sched_result()) != nullptr) {
      ++nof_cg_puschs_before;
    }
  }
  ASSERT_GT(nof_cg_puschs_before, 0U) << "the activated UE was given no CG PUSCH occasion to begin with";

  sched->handle_ue_config_applied(to_du_ue_index(0));

  unsigned nof_cg_puschs_after = 0;
  unsigned nof_extra_dcis      = 0;
  for (unsigned i = 0; i != window_slots; ++i) {
    run_slot();
    if (find_ue_pusch(cs_rnti, *last_sched_result()) != nullptr) {
      ++nof_cg_puschs_after;
    }
    if (find_ue_ul_pdcch(cs_rnti) != nullptr) {
      ++nof_extra_dcis;
    }
  }

  EXPECT_EQ(nof_extra_dcis, 0U) << "a second activation DCI was sent for an already-activated UE";
  EXPECT_EQ(nof_cg_puschs_after, nof_cg_puschs_before)
      << "the CG PUSCH rate changed after a repeated configuration-applied indication: the UE was activated twice";
}

/// A CRC outcome for a CG PUSCH occasion, together with whether it should count as the UE having transmitted.
struct cg_crc_confirmation_params {
  std::string name;
  bool        crc_ok;
  /// The gNB reports a CG PUSCH as DTX when a CRC KO comes with a SINR below scheduler_ue_expert_config::
  /// cg_pusch_sinr_threshold_dB (-8 dB by default), or with a non-finite one; anything else, a CRC KO carrying no
  /// SINR included, means the UE did transmit.
  std::optional<float> sinr_dB;
};

/// Formatter for CRC confirmation params, used by gtest. Avoids the fallback raw-byte printer, which reads
/// uninitialized padding bytes.
void PrintTo(const cg_crc_confirmation_params& value, ::std::ostream* os)
{
  *os << value.name;
}

class configured_grant_type2_crc_confirmation_test : public configured_grant_scheduler_test,
                                                     public ::testing::WithParamInterface<cg_crc_confirmation_params>
{
protected:
  configured_grant_type2_crc_confirmation_test() : configured_grant_scheduler_test(cg_test_params{.type2 = true}) {}
};

TEST_P(configured_grant_type2_crc_confirmation_test, non_dtx_crc_confirms_activation_and_stops_retries)
{
  // A CRC indication that is not a DTX proves the UE transmitted on its CG occasion, which can only happen if it
  // received the activation DCI. That confirms the activation just as a confirmation message would, so the scheduler
  // must stop retrying. Note that a CRC KO confirms as much as a CRC OK: both mean the UE did transmit.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));

  // Without pending UL data the retry would never trigger and this test would pass vacuously.
  push_ul_data();

  ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
      << "No CG Type 2 activation DCI was allocated";

  const ul_sched_info* grant = run_until_next_cg_pusch();
  ASSERT_NE(grant, nullptr) << "No CG PUSCH occasion followed the activation DCI";
  send_cg_crc(*grant, last_result_slot(), GetParam().crc_ok, GetParam().sinr_dB);

  // The UE is now confirmed, so no further activation DCI may be sent, even well past the point where a missed
  // activation would have been detected.
  const unsigned window = missed_activation_window(cg_params.period_slots);
  for (unsigned i = 0; i != window; ++i) {
    run_slot();
    ASSERT_EQ(find_ue_ul_pdcch(cs_rnti), nullptr)
        << "CG Type 2 activation was retried even though a non-DTX CRC confirmed it";
  }
}

INSTANTIATE_TEST_SUITE_P(cg_crc_outcome,
                         configured_grant_type2_crc_confirmation_test,
                         ::testing::Values(cg_crc_confirmation_params{"crc_ok", true, 10.0F},
                                           cg_crc_confirmation_params{"crc_ko_above_sinr_threshold", false, 10.0F},
                                           cg_crc_confirmation_params{"crc_ko_without_sinr", false, std::nullopt}),
                         [](const auto& p) { return p.param.name; });

TEST_F(configured_grant_type2_scheduler_test, dtx_crc_does_not_confirm_activation)
{
  // A CRC KO whose SINR is below cg_pusch_sinr_threshold_dB means the gNB detected nothing on the CG occasion, i.e.
  // the UE did not transmit. That says nothing about whether it received the activation DCI, so it must not confirm
  // the activation and the retry must still go ahead.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  push_ul_data();

  const slot_point first_pdcch_slot = run_until_next_ul_pdcch(cg_params.period_slots + safety_margin);
  ASSERT_TRUE(first_pdcch_slot.valid()) << "No CG Type 2 activation DCI was allocated";

  const ul_sched_info* grant = run_until_next_cg_pusch();
  ASSERT_NE(grant, nullptr) << "No CG PUSCH occasion followed the activation DCI";
  // Well below the -8 dB default threshold, so the PUSCH is reported as DTX.
  send_cg_crc(*grant, last_result_slot(), /*crc_ok=*/false, /*sinr_dB=*/-20.0F);

  const slot_point retry_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  EXPECT_TRUE(retry_pdcch_slot.valid())
      << "CG Type 2 activation was treated as confirmed by a DTX, so it was never retried";
}

TEST_F(configured_grant_type2_scheduler_test, ko_crc_with_infinite_sinr_does_not_confirm_activation)
{
  // An occasion the UE did not transmit on can yield an infinite SINR from a degenerate noise estimate, which sails
  // past cg_pusch_sinr_threshold_dB and would otherwise read as a transmission. A CRC KO reporting a perfect SINR is
  // self-contradictory, so it must not confirm the activation: doing so drops the UE from the pending-activation list
  // and permanently disables the missed-activation detection, leaving the CG never re-activated.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  push_ul_data();

  const slot_point first_pdcch_slot = run_until_next_ul_pdcch(cg_params.period_slots + safety_margin);
  ASSERT_TRUE(first_pdcch_slot.valid()) << "No CG Type 2 activation DCI was allocated";

  const ul_sched_info* grant = run_until_next_cg_pusch();
  ASSERT_NE(grant, nullptr) << "No CG PUSCH occasion followed the activation DCI";
  send_cg_crc(*grant,
              last_result_slot(),
              /*crc_ok=*/false,
              /*sinr_dB=*/std::numeric_limits<float>::infinity());

  const slot_point retry_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  EXPECT_TRUE(retry_pdcch_slot.valid())
      << "CG Type 2 activation was treated as confirmed by a CRC KO reporting an infinite SINR, so it was never "
         "retried";
}

TEST_F(configured_grant_type2_scheduler_test, discarded_cg_pusch_does_not_count_as_a_missed_activation)
{
  // A CG PUSCH that the lower layers discarded never reached the PHY, so no CRC will ever be reported for it. That
  // silence says nothing about whether the UE received the activation DCI, so the occasion must not count towards
  // missed-activation detection. If every CG occasion is discarded, the activation must never be retried.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  push_ul_data();

  ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
      << "No CG Type 2 activation DCI was allocated";

  unsigned       nof_discarded = 0;
  const unsigned window        = missed_activation_window(cg_params.period_slots);
  for (unsigned i = 0; i != window; ++i) {
    run_slot();
    ASSERT_EQ(find_ue_ul_pdcch(cs_rnti), nullptr)
        << "CG Type 2 activation was retried although every CG PUSCH was discarded by the lower layers";
    if (find_ue_pusch(cs_rnti, *last_sched_result()) == nullptr) {
      continue;
    }
    // Report the CG PUSCH of this slot as discarded. Only the PUSCH is dropped: a discarded activation PDCCH is a
    // separate condition that invalidates the attempt outright.
    scheduler_slot_handler::error_outcome err{};
    err.pusch_and_pucch_discarded = true;
    sched->handle_error_indication(last_result_slot(), to_du_cell_index(0), err);
    ++nof_discarded;
  }

  // Guard against a vacuous pass: the detector must have had enough occasions to release the UE, had they counted.
  EXPECT_GE(nof_discarded, nof_missed_crcs_for_release)
      << "too few CG occasions were discarded to exercise missed-activation detection";
}

/// Type 2 CG whose period is shorter than max_expected_crc_delay, so CG occasions elapse faster than the scheduler
/// retires them and the per-UE list of slots expecting a CRC is driven to its capacity.
class configured_grant_type2_short_period_test : public configured_grant_scheduler_test
{
protected:
  configured_grant_type2_short_period_test() :
    configured_grant_scheduler_test(
        cg_test_params{.periodicity = cg_configuration::periodicity_t::sl10, .period_slots = 10, .type2 = true})
  {
  }
};

TEST_F(configured_grant_type2_short_period_test, missed_activation_is_detected_when_crc_expectations_saturate)
{
  // More occasions are outstanding than the fixed-capacity list of slots expecting a CRC can hold, so the scheduler
  // stops recording new ones until an entry is retired. That must neither trip the container's bounds nor stall
  // detection: the activation still has to be retried.
  // The list saturates once its capacity-th occasion arrives before the first one is retired.
  static_assert((nof_missed_crcs_for_release - 1) * 10U <= max_expected_crc_delay,
                "CG period must be short enough for the CRC expectation list to reach capacity");

  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));
  push_ul_data();

  const slot_point first_pdcch_slot = run_until_next_ul_pdcch(cg_params.period_slots + safety_margin);
  ASSERT_TRUE(first_pdcch_slot.valid()) << "No CG Type 2 activation DCI was allocated";

  const slot_point retry_pdcch_slot = run_until_next_ul_pdcch(missed_activation_window(cg_params.period_slots));
  ASSERT_TRUE(retry_pdcch_slot.valid())
      << "CG Type 2 activation was never retried: saturated CRC expectations stalled missed-activation detection";
  ASSERT_NO_FATAL_FAILURE(assert_is_cg_activation_dci(*find_ue_ul_pdcch(cs_rnti)));
}

/// Type 2 CG where the UE-dedicated SearchSpace monitors DCI formats 0_1/1_1, so the activation is a DCI 0_1.
class configured_grant_type2_f0_1_scheduler_test : public configured_grant_scheduler_test
{
protected:
  configured_grant_type2_f0_1_scheduler_test() :
    configured_grant_scheduler_test(cg_test_params{.type2 = true, .type2_dci_f0_1 = true})
  {
  }
};

TEST_F(configured_grant_type2_f0_1_scheduler_test, activation_dci_f0_1_is_a_valid_cg_activation)
{
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));

  ASSERT_TRUE(run_until_next_ul_pdcch(cg_params.period_slots + safety_margin).valid())
      << "No CG Type 2 activation DCI was allocated";

  const pdcch_ul_information* pdcch = find_ue_ul_pdcch(cs_rnti);
  ASSERT_NE(pdcch, nullptr);
  ASSERT_EQ(pdcch->dci.type(), dci_ul_rnti_config_type::cs_rnti_f0_1);
  const dci_0_1_cs_rnti_configuration& dci = pdcch->dci.as_cs_rnti_f0_1();

  // Activation signature, as per TS 38.213, Section 10.2, Table 10.2-1.
  EXPECT_FALSE(dci.new_data_indicator);
  EXPECT_EQ(dci.harq_process_number, 0);
  EXPECT_EQ(dci.redundancy_version, 0);

  // The CG PUSCH carries UL-SCH. A value of 0 tells the UE not to transmit UL-SCH on the PUSCH and, together with an
  // all-zero CSI request and SRS request, forms a combination a UE "is not expected to receive" and may discard
  // outright, as per TS 38.212, Section 7.3.1.1.2.
  EXPECT_EQ(dci.ul_sch_indicator, 1U) << "UL-SCH indicator must be set, otherwise the UE transmits nothing";

  // The activation must actually result in periodic CG PUSCHs.
  ASSERT_NE(run_until_next_cg_pusch(), nullptr) << "No CG PUSCH followed the DCI 0_1 activation";
}

class configured_grant_type2_scheduler_duplex_test : public configured_grant_scheduler_test,
                                                     public ::testing::WithParamInterface<cg_duplex_test_params>
{
protected:
  configured_grant_type2_scheduler_duplex_test() :
    configured_grant_scheduler_test(cg_test_params{.type2 = true}, make_cell_builder_params(GetParam()))
  {
  }
};

TEST_P(configured_grant_type2_scheduler_duplex_test, cg_grants_are_allocated_after_ue_is_ready_for_activation)
{
  // The configuration-applied indication causes notify_ue_ready_for_activation() to enqueue the UE for Type 2
  // activation.
  ASSERT_NO_FATAL_FAILURE(add_type2_cg_ue(/*notify_config_applied=*/true));

  ASSERT_NE(run_until_next_cg_pusch(), nullptr)
      << "No CG PUSCH was scheduled after the UE became ready for Type 2 activation";
}

INSTANTIATE_TEST_SUITE_P(
    cg_duplex,
    configured_grant_type2_scheduler_duplex_test,
    ::testing::Values(
        cg_duplex_test_params{"FDD", std::nullopt},
        cg_duplex_test_params{"TDD_6D1S3U", tdd_ul_dl_config_common{subcarrier_spacing::kHz30, {10, 6, 10, 3, 0}}},
        cg_duplex_test_params{"TDD_3D1S6U", tdd_ul_dl_config_common{subcarrier_spacing::kHz30, {10, 3, 10, 6, 0}}}),
    [](const auto& p) { return p.param.name; });

} // namespace
