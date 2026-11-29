// SPDX-FileCopyrightText: Copyright (C) 2021-2026 Software Radio Systems Limited
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI

#include "apps/services/pcap/pcap_service.h"
#include "apps/units/flexible_o_du/o_du_high/o_du_high_pcaps.h"
#include "apps/units/o_cu_cp/o_cu_cp_pcaps.h"
#include "apps/units/o_cu_up/o_cu_up_pcaps.h"
#include "ocudu/pcap/dlt_pcap.h"
#include "ocudu/pcap/mac_pcap.h"
#include "ocudu/pcap/rlc_pcap.h"
#include "ocudu/support/executors/manual_task_worker.h"
#include "ocudu/support/signal_observer.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace ocudu;
using namespace ocudu::app_services;

/// \file
/// \brief Unit tests for the pcap_service application service.
///
/// These tests cover the behaviour introduced by work item 527:
///  - DLT PCAP deduplication by layer (shared F1AP/E1AP in a monolithic gNB).
///  - The enabled state has priority over the creation order: a disabled layer requested enabled is upgraded.
///  - E2AP PCAPs are created per-unit and are NOT deduplicated.
///  - Disabled PCAPs are null sinks and never invoke lazy PDU producers.
///  - close()/flush()/reset() cover all owned PCAPs; reset() turns handed-out references into no-ops.
///  - Signal-dispatcher wiring triggers flush on shutdown.
///  - Late-binding proxies are no-ops until connected.
///  - The service destructor closes the PCAPs.

namespace {

/// Fixture that constructs a pcap_service with a real signal dispatcher and a manual executor.
class pcap_service_test : public ::testing::Test
{
protected:
  void SetUp() override
  {
    pcap_logger.set_level(ocudulog::basic_levels::warning);
    ocudulog::init();

    pcap_service_dependencies deps{.signal_source = dispatcher, .logger = pcap_logger};
    mgr = std::make_unique<pcap_service>(deps);
  }

  void TearDown() override
  {
    ocudulog::flush();
    for (const auto& path : temp_paths) {
      std::remove(path.c_str());
    }
  }

  /// \brief Returns a path for a PCAP output file that is unique to the current test.
  ///
  /// The path is prefixed with the test name and lives in the gtest temporary directory, so tests neither collide
  /// with each other nor pollute /tmp. Any stale file left over from a previous run is removed upfront, so that
  /// "file was not created" assertions are reliable. All paths are removed again in TearDown().
  std::string temp_file(const std::string& name)
  {
    const ::testing::TestInfo* info = ::testing::UnitTest::GetInstance()->current_test_info();
    std::string path = ::testing::TempDir() + info->test_case_name() + "_" + info->name() + "_" + name + ".pcap";
    if (std::find(temp_paths.begin(), temp_paths.end(), path) == temp_paths.end()) {
      std::remove(path.c_str());
      temp_paths.push_back(path);
    }
    return path;
  }

  signal_dispatcher             dispatcher;
  ocudulog::basic_logger&       pcap_logger = ocudulog::fetch_basic_logger("PCAP");
  manual_task_worker            worker{1024, false};
  std::unique_ptr<pcap_service> mgr;
  std::vector<std::string>      temp_paths;
};

/// Returns true if the given file exists on disk.
bool file_exists(const std::string& filename)
{
  std::ifstream f(filename);
  return f.good();
}

/// Returns the current size in bytes of the given file, or 0 if it does not exist.
std::ifstream::pos_type file_size(const std::string& filename)
{
  std::ifstream f(filename, std::ios::binary | std::ios::ate);
  return f.good() ? f.tellg() : std::ifstream::pos_type{0};
}

/// PDU used by the write-path tests.
byte_buffer test_pdu()
{
  return byte_buffer{byte_buffer::fallback_allocation_tag{}, {1, 2, 3}};
}

/// Fake CU-CP PCAP executor mapper that returns the same worker for every layer.
class fake_cu_cp_exec_mapper final : public cu_cp_pcap_executor_mapper
{
public:
  explicit fake_cu_cp_exec_mapper(manual_task_worker& w) : worker(w) {}

  task_executor& get_ngap_executor() override { return worker; }
  task_executor& get_xnap_executor() override { return worker; }
  task_executor& get_f1ap_executor() override { return worker; }
  task_executor& get_e1ap_executor() override { return worker; }
  task_executor& get_e2ap_executor() override { return worker; }

  manual_task_worker& worker;
};

/// Fake CU-UP PCAP executor mapper that returns the same worker for every layer.
class fake_cu_up_exec_mapper final : public cu_up_pcap_executor_mapper
{
public:
  explicit fake_cu_up_exec_mapper(manual_task_worker& w) : worker(w) {}

  task_executor& get_e2ap_executor() override { return worker; }
  task_executor& get_f1u_executor() override { return worker; }
  task_executor& get_e1ap_executor() override { return worker; }
  task_executor& get_ngu_executor() override { return worker; }

  manual_task_worker& worker;
};

/// Fake DU PCAP executor mapper that returns the same worker for every layer.
class fake_du_exec_mapper final : public du_pcap_executor_mapper
{
public:
  explicit fake_du_exec_mapper(manual_task_worker& w) : worker(w) {}

  task_executor& get_f1ap_executor() override { return worker; }
  task_executor& get_e2ap_executor() override { return worker; }
  task_executor& get_f1u_executor() override { return worker; }
  task_executor& get_mac_executor() override { return worker; }
  task_executor& get_rlc_executor() override { return worker; }

  manual_task_worker& worker;
};

} // namespace

namespace {

/// Creates a shared DLT PCAP through a registered slot, mirroring how the unit factories register their DLT
/// PCAPs in the manager. The returned reference is the stable proxy handed out to consumers.
dlt_pcap& make_dlt_pcap(pcap_service&             m,
                        const std::string&        name,
                        const std::string&        filename,
                        bool                      enabled,
                        task_executor&            w,
                        dlt_pcap_slot::factory_fn factory = create_ngap_pcap)
{
  auto  slot_impl = std::make_unique<dlt_pcap_slot>(factory);
  auto& slot      = static_cast<dlt_pcap_slot&>(
      m.register_shared_pcap_slot(name, enabled, filename, "", std::move(slot_impl), enabled ? &w : nullptr));
  return slot.proxy();
}

/// Creates a never-deduplicated DLT PCAP through a registered slot (per-component PCAPs such as E2AP).
dlt_pcap& make_unique_dlt_pcap(pcap_service& m, const std::string& filename, bool enabled, task_executor& w)
{
  auto  slot_impl = std::make_unique<dlt_pcap_slot>(create_e2ap_pcap);
  auto& slot      = static_cast<dlt_pcap_slot&>(
      m.register_unique_pcap_slot(enabled, filename, std::move(slot_impl), enabled ? &w : nullptr));
  return slot.proxy();
}

/// Creates a MAC PCAP through a DU-owned slot, mirroring how the DU unit factory registers the MAC PCAP in the
/// manager. The returned reference is the stable proxy handed out to consumers.
mac_pcap&
make_mac_pcap(pcap_service& m, const std::string& filename, bool enabled, const std::string& type, task_executor& w)
{
  const auto pcap_type = type == "dlt" ? mac_pcap_type::dlt : mac_pcap_type::udp;
  auto       slot_impl = std::make_unique<mac_pcap_slot>(pcap_type);
  // On deduplication the manager returns the already-registered slot; the cast is safe by construction, as the
  // "mac" name is only ever registered with a mac_pcap_slot.
  auto& slot = static_cast<mac_pcap_slot&>(
      m.register_shared_pcap_slot("mac", enabled, filename, type, std::move(slot_impl), enabled ? &w : nullptr));
  return slot.proxy();
}

/// Creates an RLC PCAP through a DU-owned slot, mirroring how the DU unit factory registers the RLC PCAP in the
/// manager. The returned reference is the stable proxy handed out to consumers.
rlc_pcap&
make_rlc_pcap(pcap_service& m, const std::string& filename, bool enabled, const std::string& rb_type, task_executor& w)
{
  auto slot_impl = std::make_unique<rlc_pcap_slot>(rb_type != "drb", rb_type != "srb");
  // See make_mac_pcap: the cast retrieves the registered slot on deduplication.
  auto& slot = static_cast<rlc_pcap_slot&>(
      m.register_shared_pcap_slot("rlc", enabled, filename, rb_type, std::move(slot_impl), enabled ? &w : nullptr));
  return slot.proxy();
}

} // namespace

// =====================================================================================================================
// Enabled state has priority over creation order
// =====================================================================================================================

/// A layer created disabled and later requested enabled is transparently upgraded to a real writer. This is the
/// core behaviour that makes a shared layer (e.g. F1-U in a monolithic gNB) honour the configuration of any unit
/// that enables it, regardless of the order in which the units are created.
TEST_F(pcap_service_test, dlt_pcap_disabled_then_enabled_is_upgraded)
{
  dlt_pcap& first  = make_dlt_pcap(*mgr, "f1ap", temp_file("off"), false, worker);
  dlt_pcap& second = make_dlt_pcap(*mgr, "f1ap", temp_file("on"), true, worker);

  // The reference is stable across the upgrade: it is the same (proxy) sink.
  EXPECT_EQ(&first, &second);
  EXPECT_TRUE(file_exists(temp_file("on")));
  EXPECT_FALSE(file_exists(temp_file("off")));

  // A reference obtained while the layer was disabled now writes to the enabled writer.
  first.push_pdu(test_pdu());
  first.flush();
  SUCCEED();
}

/// A layer created enabled stays enabled even if a later unit requests it disabled.
TEST_F(pcap_service_test, dlt_pcap_enabled_then_disabled_stays_enabled)
{
  dlt_pcap& first  = make_dlt_pcap(*mgr, "e1ap", temp_file("on"), true, worker);
  dlt_pcap& second = make_dlt_pcap(*mgr, "e1ap", temp_file("off"), false, worker);

  EXPECT_EQ(&first, &second);
  EXPECT_TRUE(file_exists(temp_file("on")));
}

/// Creating the same layer twice returns the same object (deduplication).
TEST_F(pcap_service_test, dlt_pcap_deduplicated_by_layer)
{
  dlt_pcap& first  = make_dlt_pcap(*mgr, "f1ap", temp_file("f1ap"), true, worker);
  dlt_pcap& second = make_dlt_pcap(*mgr, "f1ap", temp_file("f1ap_other"), true, worker);

  // The second call must return the existing sink, not create a new one.
  EXPECT_EQ(&first, &second);
}

/// The first filename of an enabled layer wins: a later request with a different filename logs a warning and is
/// ignored.
TEST_F(pcap_service_test, dlt_pcap_first_filename_wins)
{
  dlt_pcap& first  = make_dlt_pcap(*mgr, "e1ap", temp_file("first"), true, worker);
  dlt_pcap& second = make_dlt_pcap(*mgr, "e1ap", temp_file("second"), true, worker);

  EXPECT_EQ(&first, &second);
  EXPECT_TRUE(file_exists(temp_file("first")));
  EXPECT_FALSE(file_exists(temp_file("second")));
}

/// Different layers produce distinct sinks.
TEST_F(pcap_service_test, dlt_pcap_different_layers_distinct)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("ngap"), true, worker);
  dlt_pcap& xnap = make_dlt_pcap(*mgr, "xnap", temp_file("xnap"), true, worker);
  dlt_pcap& f1ap = make_dlt_pcap(*mgr, "f1ap", temp_file("f1ap"), true, worker);
  dlt_pcap& e1ap = make_dlt_pcap(*mgr, "e1ap", temp_file("e1ap"), true, worker);

  EXPECT_NE(&ngap, &xnap);
  EXPECT_NE(&ngap, &f1ap);
  EXPECT_NE(&ngap, &e1ap);
  EXPECT_NE(&f1ap, &e1ap);
}

/// MAC PCAPs follow the same priority rules as DLT layers.
TEST_F(pcap_service_test, mac_pcap_disabled_then_enabled_is_upgraded)
{
  mac_pcap& first  = make_mac_pcap(*mgr, temp_file("off"), false, "udp", worker);
  mac_pcap& second = make_mac_pcap(*mgr, temp_file("on"), true, "udp", worker);

  EXPECT_EQ(&first, &second);
  EXPECT_TRUE(file_exists(temp_file("on")));
  EXPECT_FALSE(file_exists(temp_file("off")));
}

/// RLC PCAPs follow the same priority rules as DLT layers.
TEST_F(pcap_service_test, rlc_pcap_disabled_then_enabled_is_upgraded)
{
  rlc_pcap& first  = make_rlc_pcap(*mgr, temp_file("off"), false, "all", worker);
  rlc_pcap& second = make_rlc_pcap(*mgr, temp_file("on"), true, "all", worker);

  EXPECT_EQ(&first, &second);
  EXPECT_TRUE(file_exists(temp_file("on")));
  EXPECT_FALSE(file_exists(temp_file("off")));
}

// =====================================================================================================================
// NG-U / F1-U (GTP-U) DLT PCAPs
// =====================================================================================================================

/// NG-U and F1-U are distinct named GTP-U PCAPs.
TEST_F(pcap_service_test, ngu_and_f1u_are_distinct)
{
  dlt_pcap& ngu = make_dlt_pcap(*mgr, "ngu", temp_file("ngu"), true, worker, create_gtpu_pcap);
  dlt_pcap& f1u = make_dlt_pcap(*mgr, "f1u", temp_file("f1u"), true, worker, create_gtpu_pcap);

  EXPECT_NE(&ngu, &f1u);
}

/// Each named GTP-U PCAP is also deduplicated.
TEST_F(pcap_service_test, f1u_deduplicated_by_name)
{
  dlt_pcap& first  = make_dlt_pcap(*mgr, "f1u", temp_file("f1u"), true, worker, create_gtpu_pcap);
  dlt_pcap& second = make_dlt_pcap(*mgr, "f1u", temp_file("f1u_other"), true, worker, create_gtpu_pcap);

  EXPECT_EQ(&first, &second);
}

/// In a monolithic gNB the F1-U PCAP is shared by the CU-UP and the DU: the CU-UP creates it first (disabled) and
/// the DU requests it enabled. The enabled configuration wins, and the reference the CU-UP obtained earlier
/// transparently writes to the DU-configured file.
TEST_F(pcap_service_test, cu_up_and_du_share_f1u_with_enabled_priority)
{
  fake_cu_up_exec_mapper cu_up_mapper{worker};
  fake_du_exec_mapper    du_mapper{worker};

  o_cu_up_unit_config cu_up_cfg;
  cu_up_cfg.cu_up_cfg.pcap_cfg.ngu.enabled  = false;
  cu_up_cfg.cu_up_cfg.pcap_cfg.e1ap.enabled = false;
  cu_up_cfg.cu_up_cfg.pcap_cfg.f1u.enabled  = false;
  cu_up_cfg.cu_up_cfg.pcap_cfg.f1u.filename = temp_file("cu_up_f1u");
  cu_up_cfg.e2_cfg.pcaps.enabled            = false;
  o_cu_up_pcaps cu_up_pcaps                 = create_cu_up_pcaps(cu_up_cfg, *mgr, cu_up_mapper);

  o_du_high_unit_config du_cfg;
  du_cfg.du_high_cfg.config.pcaps.f1ap.enabled = false;
  du_cfg.du_high_cfg.config.pcaps.f1u.enabled  = true;
  du_cfg.du_high_cfg.config.pcaps.f1u.filename = temp_file("du_f1u");
  du_cfg.du_high_cfg.config.pcaps.rlc.enabled  = false;
  du_cfg.du_high_cfg.config.pcaps.mac.enabled  = false;
  du_cfg.e2_cfg.pcaps.enabled                  = false;
  o_du_high_pcaps du_pcaps                     = create_du_pcaps(du_cfg, *mgr, du_mapper);

  // The DU's enabled configuration wins; the CU-UP's disabled filename is not created.
  EXPECT_TRUE(file_exists(temp_file("du_f1u")));
  EXPECT_FALSE(file_exists(temp_file("cu_up_f1u")));

  // Both units talk to the same upgraded sink.
  cu_up_pcaps.f1u->push_pdu(test_pdu());
  du_pcaps.f1u->push_pdu(test_pdu());
  cu_up_pcaps.f1u->flush();
  SUCCEED();
}

// =====================================================================================================================
// Disabled PCAPs become null sinks
// =====================================================================================================================

/// A disabled DLT PCAP is created as a null sink and does not create any output file.
TEST_F(pcap_service_test, disabled_dlt_pcap_is_null)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("should_not_exist"), false, worker);

  ngap.push_pdu(test_pdu());
  ngap.flush();
  ngap.close();

  EXPECT_FALSE(file_exists(temp_file("should_not_exist")));
}

/// A disabled MAC PCAP is created as a null sink and accepts calls without creating a file.
TEST_F(pcap_service_test, disabled_mac_pcap_is_null)
{
  mac_pcap& mac = make_mac_pcap(*mgr, temp_file("should_not_exist_mac"), false, "udp", worker);

  mac.push_pdu(mac_nr_context_info{}, test_pdu());
  mac.flush();
  mac.close();

  EXPECT_FALSE(file_exists(temp_file("should_not_exist_mac")));
}

/// A disabled RLC PCAP is created as a null sink and accepts calls without creating a file.
TEST_F(pcap_service_test, disabled_rlc_pcap_is_null)
{
  rlc_pcap& rlc = make_rlc_pcap(*mgr, temp_file("should_not_exist_rlc"), false, "all", worker);

  rlc.flush();
  rlc.close();

  EXPECT_FALSE(file_exists(temp_file("should_not_exist_rlc")));
}

// =====================================================================================================================
// Lazy PDU producers
// =====================================================================================================================

/// A disabled sink must not invoke the PDU producer: the copy/encoding cost is only paid when the PCAP is enabled.
TEST_F(pcap_service_test, disabled_sink_does_not_invoke_pdu_producer)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("disabled"), false, worker);

  bool invoked = false;
  ngap.push_pdu([&invoked]() {
    invoked = true;
    return test_pdu();
  });

  EXPECT_FALSE(invoked);
}

/// An enabled sink invokes the PDU producer and writes the produced PDU.
TEST_F(pcap_service_test, enabled_sink_invokes_pdu_producer)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("enabled"), true, worker);

  bool invoked = false;
  ngap.push_pdu([&invoked]() {
    invoked = true;
    return test_pdu();
  });
  ngap.flush();

  EXPECT_TRUE(invoked);
  EXPECT_TRUE(file_exists(temp_file("enabled")));
}

/// An empty PDU produced by a failing producer (e.g. failed ASN.1 pack) is silently skipped.
TEST_F(pcap_service_test, empty_produced_pdu_is_skipped)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("empty"), true, worker);

  ngap.push_pdu([]() { return byte_buffer{}; });
  ngap.flush();

  SUCCEED();
}

/// A \c std::nullopt produced by a failed producer (e.g. failed ASN.1 pack) is silently skipped.
TEST_F(pcap_service_test, nullopt_produced_pdu_is_skipped)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("nullopt"), true, worker);

  ngap.push_pdu([]() -> std::optional<byte_buffer> { return std::nullopt; });
  ngap.flush();

  SUCCEED();
}

/// A disabled RLC sink must not invoke the PDU producer (symmetry with the DLT/MAC sinks).
TEST_F(pcap_service_test, disabled_rlc_sink_does_not_invoke_pdu_producer)
{
  rlc_pcap& rlc = make_rlc_pcap(*mgr, temp_file("rlc_disabled"), false, "all", worker);

  const pcap_rlc_pdu_context ctx{to_du_ue_index(0), rb_id_t{srb_id_t::srb0}, true};
  bool                       invoked = false;
  rlc.push_pdu(ctx, [&invoked]() {
    invoked = true;
    return byte_buffer_slice{};
  });

  EXPECT_FALSE(invoked);
}

/// An enabled RLC sink invokes the PDU producer and writes the produced PDU.
TEST_F(pcap_service_test, enabled_rlc_sink_invokes_pdu_producer)
{
  rlc_pcap& rlc = make_rlc_pcap(*mgr, temp_file("rlc_enabled"), true, "all", worker);

  const pcap_rlc_pdu_context ctx{to_du_ue_index(0), rb_id_t{srb_id_t::srb0}, true};
  rlc.push_pdu(ctx, []() { return byte_buffer_slice{test_pdu()}; });
  rlc.flush();

  EXPECT_TRUE(file_exists(temp_file("rlc_enabled")));
}

// =====================================================================================================================
// E2AP PCAPs are per-unit (NOT deduplicated)
// =====================================================================================================================

/// E2AP PCAPs are NOT deduplicated: each call creates a new instance, because each unit (CU-CP, CU-UP, DU)
/// has its own E2 config and filename.
TEST_F(pcap_service_test, e2ap_pcaps_are_per_unit)
{
  dlt_pcap& cu_cp_e2 = make_unique_dlt_pcap(*mgr, temp_file("e2_cu_cp"), true, worker);
  dlt_pcap& cu_up_e2 = make_unique_dlt_pcap(*mgr, temp_file("e2_cu_up"), true, worker);
  dlt_pcap& du_e2    = make_unique_dlt_pcap(*mgr, temp_file("e2_du"), true, worker);

  EXPECT_NE(&cu_cp_e2, &cu_up_e2);
  EXPECT_NE(&cu_cp_e2, &du_e2);
  EXPECT_NE(&cu_up_e2, &du_e2);
}

// =====================================================================================================================
// Lifecycle: close / flush / reset
// =====================================================================================================================

/// close() does not destroy the PCAP objects; they are still usable afterwards.
TEST_F(pcap_service_test, close_does_not_destroy_pcaps)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("close"), true, worker);
  mgr->close();

  // The object is still valid; this must not crash.
  ngap.flush();
  SUCCEED();
}

/// flush() visits all owned PCAPs and must not crash when some types were not created.
TEST_F(pcap_service_test, flush_with_partial_pcaps)
{
  make_dlt_pcap(*mgr, "ngap", temp_file("flush"), true, worker);
  make_dlt_pcap(*mgr, "ngu", temp_file("flush_ngu"), true, worker, create_gtpu_pcap);
  // Note: no MAC/RLC PCAPs created.
  mgr->flush();
  SUCCEED();
}

/// reset() destroys all owned PCAPs; after reset the manager can be reused.
TEST_F(pcap_service_test, reset_clears_and_allows_reuse)
{
  make_dlt_pcap(*mgr, "ngap", temp_file("reset1"), true, worker);
  mgr->reset();

  // After reset the manager should accept new PCAPs and create the file.
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("reset2"), true, worker);
  ngap.push_pdu(test_pdu());
  ngap.flush();

  EXPECT_TRUE(file_exists(temp_file("reset2")));
}

/// References handed out before reset() stay valid afterwards but become no-ops.
TEST_F(pcap_service_test, reset_makes_references_noop_but_valid)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("noop"), true, worker);
  mgr->reset();

  // Must not crash and must not resurrect any writer.
  ngap.push_pdu(test_pdu());
  bool invoked = false;
  ngap.push_pdu([&invoked]() {
    invoked = true;
    return test_pdu();
  });
  ngap.flush();

  EXPECT_FALSE(invoked);
}

// =====================================================================================================================
// Signal-dispatcher wiring (flush on shutdown)
// =====================================================================================================================

/// Notifying the signal dispatcher must not crash the manager: it triggers the flush callbacks attached to each PCAP.
TEST_F(pcap_service_test, signal_dispatcher_triggers_flush)
{
  make_dlt_pcap(*mgr, "ngap", temp_file("signal"), true, worker);
  make_unique_dlt_pcap(*mgr, temp_file("signal_e2"), true, worker);
  make_mac_pcap(*mgr, temp_file("signal_mac"), true, "udp", worker);
  make_rlc_pcap(*mgr, temp_file("signal_rlc"), true, "all", worker);

  // Simulate a shutdown signal.
  dispatcher.notify_signal(SIGTERM);
  SUCCEED();
}

// =====================================================================================================================
// Late-binding proxies
// =====================================================================================================================

/// A proxy connected to a manager sink forwards writes to the underlying file. This is the core of the
/// "main() is free of PCAP ordering dependencies" property: units hold proxies before writers exist.
TEST_F(pcap_service_test, connected_proxy_forwards_to_sink)
{
  dlt_pcap_proxy proxy;
  dlt_pcap&      ngap = make_dlt_pcap(*mgr, "ngap", temp_file("proxy"), true, worker);
  proxy.connect(ngap);

  proxy.push_pdu(byte_buffer{byte_buffer::fallback_allocation_tag{}, {0xde, 0xad}});
  ngap.flush();

  EXPECT_TRUE(file_exists(temp_file("proxy")));
}

/// A proxy created before any PCAP writer is a no-op: it accepts calls without crashing and writes nothing.
TEST_F(pcap_service_test, unconnected_proxy_is_noop)
{
  dlt_pcap_proxy proxy;

  // No target connected: these calls must be silently dropped.
  proxy.push_pdu(test_pdu());
  proxy.flush();
  proxy.close();

  SUCCEED();
}

/// An unconnected proxy does not invoke a lazy PDU producer.
TEST_F(pcap_service_test, unconnected_proxy_does_not_invoke_producer)
{
  dlt_pcap_proxy proxy;

  bool invoked = false;
  proxy.push_pdu([&invoked]() {
    invoked = true;
    return test_pdu();
  });

  EXPECT_FALSE(invoked);
}

/// A disconnected proxy becomes a no-op again, so it does not dangle after the manager is reset.
TEST_F(pcap_service_test, proxy_disconnect_makes_it_noop)
{
  dlt_pcap_proxy proxy;
  dlt_pcap&      ngap = make_dlt_pcap(*mgr, "ngap", temp_file("disconnect"), true, worker);
  proxy.connect(ngap);
  proxy.disconnect();

  // After disconnect the proxy must behave as an unconnected no-op.
  proxy.push_pdu(test_pdu());
  proxy.flush();
  SUCCEED();
}

// =====================================================================================================================
// Unit configurations
// =====================================================================================================================

/// The DU unit configuration wires the MAC/RLC proxies handed out in unit_pcaps to the created writers.
TEST_F(pcap_service_test, du_pcaps_wire_mac_and_rlc_proxies)
{
  fake_du_exec_mapper du_mapper{worker};

  o_du_high_unit_config du_cfg;
  du_cfg.du_high_cfg.config.pcaps.f1ap.enabled = false;
  du_cfg.du_high_cfg.config.pcaps.f1u.enabled  = false;
  du_cfg.du_high_cfg.config.pcaps.rlc.enabled  = true;
  du_cfg.du_high_cfg.config.pcaps.rlc.filename = temp_file("rlc");
  du_cfg.du_high_cfg.config.pcaps.rlc.rb_type  = "all";
  du_cfg.du_high_cfg.config.pcaps.mac.enabled  = true;
  du_cfg.du_high_cfg.config.pcaps.mac.filename = temp_file("mac");
  du_cfg.du_high_cfg.config.pcaps.mac.type     = "udp";
  du_cfg.e2_cfg.pcaps.enabled                  = false;

  o_du_high_pcaps pcaps = create_du_pcaps(du_cfg, *mgr, du_mapper);
  ASSERT_NE(pcaps.mac, nullptr);
  ASSERT_NE(pcaps.rlc, nullptr);

  // Writes through the proxies reach the files: a non-empty file proves the records were delivered.
  pcaps.mac->push_pdu(mac_nr_context_info{}, test_pdu());
  pcaps.mac->flush();
  pcaps.rlc->flush();
  worker.run_pending_tasks();

  EXPECT_GT(file_size(temp_file("mac")), 0);
  EXPECT_TRUE(file_exists(temp_file("rlc")));
}

/// The CU-CP unit configuration creates the configured sinks, and the NGAP proxy is wired to the NGAP writer.
TEST_F(pcap_service_test, cu_cp_pcaps_created_from_config)
{
  fake_cu_cp_exec_mapper mapper{worker};

  o_cu_cp_unit_config cfg;
  cfg.cucp_cfg.pcap_cfg.xnap.enabled  = false;
  cfg.cucp_cfg.pcap_cfg.f1ap.enabled  = false;
  cfg.cucp_cfg.pcap_cfg.e1ap.enabled  = false;
  cfg.cucp_cfg.pcap_cfg.ngap.enabled  = true;
  cfg.cucp_cfg.pcap_cfg.ngap.filename = temp_file("ngap");
  cfg.e2_cfg.pcaps.enabled            = true;
  cfg.e2_cfg.pcaps.filename           = temp_file("e2ap");

  o_cu_cp_pcaps pcaps = create_cu_cp_pcaps(cfg, *mgr, mapper);
  ASSERT_NE(pcaps.ngap, nullptr);

  pcaps.ngap->push_pdu(test_pdu());
  pcaps.ngap->flush();
  worker.run_pending_tasks();

  // A non-empty file proves the record was delivered, not merely that the writer was created.
  EXPECT_GT(file_size(temp_file("ngap")), 0);
  EXPECT_TRUE(file_exists(temp_file("e2ap")));
}

// =====================================================================================================================
// Service destruction closes the PCAPs
// =====================================================================================================================

/// The service destructor closes the PCAPs without any manual scope-exit in the application.
TEST_F(pcap_service_test, destructor_closes_pcaps)
{
  dlt_pcap& ngap = make_dlt_pcap(*mgr, "ngap", temp_file("session"), true, worker);
  ngap.push_pdu(test_pdu());

  // The service closes and destroys its PCAPs on destruction: the file is finalized (the writer flushes
  // the pending PDU on close) and the slot (and with it the handed-out proxy) is gone.
  mgr.reset();

  EXPECT_GT(file_size(temp_file("session")), 0);
  EXPECT_TRUE(file_exists(temp_file("session")));
}
