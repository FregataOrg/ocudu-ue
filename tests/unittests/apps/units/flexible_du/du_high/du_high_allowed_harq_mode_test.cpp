// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.

#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_cli11_schema.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_translators.h"
#include "apps/units/flexible_o_du/o_du_high/du_high/du_high_config_validator.h"
#include "ocudu/du/du_high/du_high_configuration.h"
#include "ocudu/support/config_parsers.h"
#include <gtest/gtest.h>
#include <sstream>

using namespace ocudu;

namespace {

/// \brief Single-cell configuration, with the parameters a parsed one has auto-derived.
///
/// The bearers are written as configuration text and parsed by the CLI11 schema, as the application does. A bearer
/// built by hand would carry an RLC configuration of zeroes, which the validation rejects before it reaches the
/// allowed HARQ mode.
class du_high_config_bench
{
public:
  /// Adds a 5QI carrying the given allowed HARQ mode, or none when the mode is empty.
  void add_qos(five_qi_t five_qi, const std::string& allowed_harq_mode)
  {
    qos_text += "\n  - five_qi: " + std::to_string(static_cast<unsigned>(five_qi)) + R"(
    rlc:
      mode: am
      am:
        tx: {sn: 18, t-poll-retransmit: 100, max-retx-threshold: 32, poll-pdu: 16, poll-byte: -1}
        rx: {sn: 18, t-reassembly: 20, t-status-prohibit: 10}
    f1u_du:
      backoff_timer: 5)";
    qos_text += mac_text(allowed_harq_mode);
  }

  /// Adds an SRB carrying the given allowed HARQ mode, or none when the mode is empty.
  void add_srb(unsigned srb_id, const std::string& allowed_harq_mode)
  {
    srb_text += "\n  - srb_id: " + std::to_string(srb_id) + R"(
    rlc:
      tx: {sn: 12, t-poll-retransmit: 45, max-retx-threshold: 8, poll-pdu: -1, poll-byte: -1}
      rx: {sn: 12, t-reassembly: 35, t-status-prohibit: 0})";
    srb_text += mac_text(allowed_harq_mode);
  }

  /// \brief Puts the second half of the UL HARQ processes of the cell in mode B, leaving both modes available.
  ///
  /// Mode B is only accepted on an NTN cell, so the cell moves to an NTN band. The mask is written from the left, a
  /// set bit meaning mode B, and only the first \c nof_harqs processes of the cell exist.
  void add_mode_b_processes()
  {
    cell_text = R"(
  - band: 256
    dl_arfcn: 437000
    common_scs: 15
    channel_bandwidth_MHz: 5
    pusch:
      harq_mode_b: "0x00ff0000")";
  }

  /// Configuration with its auto-derived parameters filled in.
  const du_high_unit_config& derived_config()
  {
    CLI::App app{"du_high_allowed_harq_mode_test"};
    app.config_formatter(create_yaml_config_parser());
    app.allow_config_extras(CLI::config_extras_mode::error);

    du_high_parsed_config parsed_cfg;
    configure_cli11_with_du_high_config_schema(app, parsed_cfg);

    // The schema parses any stream, so the configuration needs no file on disk.
    std::istringstream input(config_text());
    app.parse_from_stream(input);

    unit_cfg = parsed_cfg.config;
    autoderive_du_high_parameters_after_parsing(unit_cfg);
    return unit_cfg;
  }

  bool validate() { return validate_du_high_config(derived_config()); }

private:
  static std::string mac_text(const std::string& allowed_harq_mode)
  {
    return allowed_harq_mode.empty() ? std::string{} : "\n    mac:\n      allowed_harq_mode: " + allowed_harq_mode;
  }

  std::string config_text() const
  {
    std::string text = "cells:" + (cell_text.empty() ? std::string{"\n  - pci: 1"} : cell_text);
    if (not qos_text.empty()) {
      text += "\nqos:" + qos_text;
    }
    if (not srb_text.empty()) {
      text += "\nsrbs:" + srb_text;
    }
    return text + "\n";
  }

  std::string         cell_text;
  std::string         qos_text;
  std::string         srb_text;
  du_high_unit_config unit_cfg;
};

} // namespace

/// TS 38.331 makes allowedHARQ-mode optional, and an absent one leaves the mapping unrestricted.
TEST(du_high_allowed_harq_mode_test, an_unset_allowed_harq_mode_is_accepted)
{
  du_high_config_bench bench;
  EXPECT_TRUE(bench.validate());
}

/// Every HARQ process of a cell is in mode A unless harq_mode_b says otherwise, so mode A is always available.
TEST(du_high_allowed_harq_mode_test, mode_a_is_accepted_on_a_cell_whose_processes_are_all_mode_a)
{
  du_high_config_bench bench;
  bench.add_qos(uint_to_five_qi(9), "mode_a");
  EXPECT_TRUE(bench.validate());
}

/// A logical channel restricted to a mode no HARQ process carries would never be multiplexed into a grant.
TEST(du_high_allowed_harq_mode_test, mode_b_is_rejected_when_no_process_is_in_mode_b)
{
  du_high_config_bench bench;
  bench.add_qos(uint_to_five_qi(9), "mode_b");
  EXPECT_FALSE(bench.validate());
}

/// The scheduler serves the SRBs in mode A, so a restriction to mode B could never be met.
TEST(du_high_allowed_harq_mode_test, srbs_cannot_ask_for_mode_b)
{
  du_high_config_bench bench;
  bench.add_mode_b_processes();
  bench.add_srb(1, "mode_b");
  EXPECT_FALSE(bench.validate());
}

/// Mode A is the mode the SRBs are served in, so they may ask for it.
TEST(du_high_allowed_harq_mode_test, srbs_may_ask_for_mode_a)
{
  du_high_config_bench bench;
  bench.add_srb(1, "mode_a");
  bench.add_srb(2, "mode_a");
  EXPECT_TRUE(bench.validate());
}

/// A DRB restricted to mode B takes a logical channel group of its own, so the 5QIs are free to differ.
TEST(du_high_allowed_harq_mode_test, five_qis_may_ask_for_different_allowed_harq_modes)
{
  du_high_config_bench bench;
  bench.add_mode_b_processes();
  bench.add_qos(uint_to_five_qi(9), "mode_a");
  bench.add_qos(uint_to_five_qi(7), "mode_b");
  EXPECT_TRUE(bench.validate());
}

/// The SRBs and the DRBs sit in different logical channel groups, so they are free to differ.
TEST(du_high_allowed_harq_mode_test, srbs_and_five_qis_may_differ_from_each_other)
{
  du_high_config_bench bench;
  bench.add_srb(1, "mode_a");
  bench.add_qos(uint_to_five_qi(9), "mode_a");
  EXPECT_TRUE(bench.validate());
}

/// The configured mode reaches the QoS configuration the DU hands to the bearer manager.
TEST(du_high_allowed_harq_mode_test, the_configured_mode_reaches_the_qos_configuration)
{
  du_high_config_bench bench;
  bench.add_qos(uint_to_five_qi(9), "mode_a");

  odu::du_high_configuration du_hi_cfg;
  generate_du_high_config(du_hi_cfg, bench.derived_config());

  ASSERT_TRUE(du_hi_cfg.ran.qos.count(uint_to_five_qi(9)) == 1);
  const auto& qos = du_hi_cfg.ran.qos.at(uint_to_five_qi(9));
  ASSERT_TRUE(qos.allowed_harq_mode.has_value());
  EXPECT_EQ(*qos.allowed_harq_mode, ul_harq_mode::mode_a);
}

/// An unconfigured 5QI leaves the mapping unrestricted.
TEST(du_high_allowed_harq_mode_test, an_unset_mode_leaves_the_qos_configuration_unrestricted)
{
  du_high_config_bench bench;
  bench.add_qos(uint_to_five_qi(9), "");

  odu::du_high_configuration du_hi_cfg;
  generate_du_high_config(du_hi_cfg, bench.derived_config());

  EXPECT_FALSE(du_hi_cfg.ran.qos.at(uint_to_five_qi(9)).allowed_harq_mode.has_value());
}

/// The configured mode reaches the SRB configuration, for the SRBs TS 38.331 gives the field to.
TEST(du_high_allowed_harq_mode_test, the_configured_mode_reaches_the_srb_configuration)
{
  du_high_config_bench bench;
  bench.add_srb(1, "mode_a");
  bench.add_srb(2, "mode_a");

  odu::du_high_configuration du_hi_cfg;
  generate_du_high_config(du_hi_cfg, bench.derived_config());

  ASSERT_TRUE(du_hi_cfg.ran.srbs.at(srb_id_t::srb1).allowed_harq_mode.has_value());
  EXPECT_EQ(*du_hi_cfg.ran.srbs.at(srb_id_t::srb1).allowed_harq_mode, ul_harq_mode::mode_a);
  ASSERT_TRUE(du_hi_cfg.ran.srbs.at(srb_id_t::srb2).allowed_harq_mode.has_value());
  EXPECT_EQ(*du_hi_cfg.ran.srbs.at(srb_id_t::srb2).allowed_harq_mode, ul_harq_mode::mode_a);
  // The configuration only takes SRB1 and SRB2, so SRB3 never carries a mode, which is what TS 38.331 asks for.
  EXPECT_FALSE(du_hi_cfg.ran.srbs.at(srb_id_t::srb3).allowed_harq_mode.has_value());
}
