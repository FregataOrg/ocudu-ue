from .common import I

LOOPBACK_CTX = """Phase 0 proves that OCUDU's PDCP, RLC and security libraries work in UE direction by wiring a UE-configured
stack (TX = uplink, RX = downlink) back-to-back with a gNB-configured stack (TX = downlink, RX = uplink) inside one test
process. Time is virtual (`timer_manager::tick()`), tasks run on `manual_task_worker`."""

I("P0-01", "Standalone link target: UE L2 base libraries without gNB upper layers", "infra build as-is S", "PREP-05",
  s="""Prove with a build target that the L2 libraries the UE reuses link without any DU/CU/scheduler library.""",
  plan=[
      "Add interface library `ocudu_ue_l2_base` in `lib/ue/CMakeLists.txt` linking exactly: `ocudu_support`, `ocudulog`, `ocudu_security`, `ocudu_pdcp`, `ocudu_rlc`, `rrc_nr_asn1`, `asn1_utils`, `ocudu_pcap` (plus what these require transitively).",
      "Add test executable `ue_l2_base_link_test` (`tests/unittests/ue/stack/`) that instantiates one object from each library (create a PDCP entity config, an RLC config, a security key, encode one RRC message, open no pcap file) so the linker must resolve symbols.",
      "Add a CMake-time check (script or `file(GENERATE)` of the link dependencies via `$<TARGET_PROPERTY:...>` / `cmake --graphviz`) that fails if the transitive closure contains any target whose name starts with `ocudu_du`, `ocudu_cu`, `ocudu_sched`, `ocudu_mac`, `ocudu_f1ap`, `ocudu_e1ap`, `ocudu_ngap`.",
      "Record the resulting target list in `docs/ue/audit/l2-base-link-closure.md`.",
  ],
  reuse=["Targets named in `lib/pdcp/CMakeLists.txt`, `lib/rlc/CMakeLists.txt`, `lib/security/CMakeLists.txt`, `lib/asn1/rrc_nr/CMakeLists.txt`, `lib/pcap/CMakeLists.txt`"],
  acc=["`ue_l2_base_link_test` builds and passes (`ctest -L ue`).", "The dependency check fails when a forbidden target is added on purpose (show in the PR)."])

I("P0-02", "UE RLC factory wrapper", "feature rlc adapt S 38.322", "P0-01",
  s="""Provide a UE-side function that creates OCUDU RLC entities without exposing gNB identifiers to UE code.""",
  ctx="""`create_rlc_entity()` (`include/ocudu/rlc/rlc_factory.h`) takes `rlc_entity_creation_message` with `gnb_du_id_t gnb_du_id`
and `du_ue_index_t ue_index`, `pcell_executor`, `ue_executor`, optional window segment pools and a PDU recycler.
The RLC implementation itself is symmetric (TS 38.322); only the creation API and log prefixes are gNB-flavoured.""",
  plan=[
      "Add `include/ocudu/ue/rlc/ue_rlc_factory.h` and `lib/ue/rlc/ue_rlc_factory.cpp` (target `ocudu_ue_rlc`): `struct ue_rlc_entity_creation_message` (rb_id, `rlc_config`, the four notifiers, `timer_manager*`, RT executor for the lower side, control executor for the upper side, optional pcap, optional pools) and `std::unique_ptr<rlc_entity> create_ue_rlc_entity(const ue_rlc_entity_creation_message&)`.",
      "Inside, fill `rlc_entity_creation_message` with fixed dummy `gnb_du_id_t::min` and `to_du_ue_index(0)`; map RT executor -> `pcell_executor`, control executor -> `ue_executor`.",
      "Inspect how RLC log lines derive 'UL'/'DL' text. If the direction strings are hard-coded for the gNB, do not change `lib/rlc` in this issue; document the mismatch in the header comment and open a `type:upstream` follow-up.",
      "Unit test `ue_rlc_factory_test`: create AM, UM and TM entities and check the three interface getters are non-null.",
  ],
  reuse=["`include/ocudu/rlc/rlc_factory.h`", "`include/ocudu/rlc/rlc_config.h`"],
  spec=["TS 38.322 §4.2.1 (RLC entities), §5.2 (data transfer)"],
  out="Changing `lib/rlc` sources.",
  acc=["`ctest -L ue_rlc` passes under `ue-asan`."])

I("P0-03", "UE PDCP configuration factory (TX uplink / RX downlink)", "feature pdcp as-is S 38.323", "P0-01",
  s="""Provide helpers that build `pdcp_config` for UE SRBs and DRBs with the security direction reversed relative to the gNB defaults.""",
  ctx="""`include/ocudu/pdcp/pdcp_config.h` defines `pdcp_security_direction { uplink, downlink }`; the default helpers set
`tx.direction = downlink` and `rx.direction = uplink` (gNB view). The UE needs the opposite, plus complete timer and
SN-size settings (the planning skeleton left discard timer, t-Reordering and max_count unset).""",
  plan=[
      "Add `include/ocudu/ue/pdcp/ue_pdcp_config.h` / `lib/ue/pdcp/ue_pdcp_config.cpp` (target `ocudu_ue_pdcp`): `pdcp_config make_ue_srb_pdcp_config()` and `pdcp_config make_ue_drb_pdcp_config(pdcp_sn_size, pdcp_rlc_mode, discard_timer, t_reordering, bool integrity_required, bool ciphering_required)`.",
      "Set `tx.direction = uplink`, `rx.direction = downlink`; fill every mandatory field explicitly (compare with the gNB default builder in the same header and mirror each field).",
      "Add `create_ue_pdcp_entity(...)` wrapper around `create_pdcp_entity()` (`include/ocudu/pdcp/pdcp_factory.h`) taking the UE executors (control, UL, DL, crypto) and `max_nof_crypto_workers = 1`.",
      "Check the ROHC handling: the audit noted an 'uplink-only ROHC' check on the RX path written from the gNB view. With ROHC disabled (MVP) confirm it does not trigger; document the finding in the header comment.",
      "Unit test `ue_pdcp_config_test`: directions are reversed, SRB config uses 12-bit SN, DRB config honours 12/18-bit, entity creation succeeds.",
  ],
  spec=["TS 38.323 §5.8 (ciphering: DIRECTION input), §5.9 (integrity)", "TS 33.501 Annex D.2.1.1, D.3.1.1 (ciphering/integrity inputs incl. DIRECTION: 0 uplink, 1 downlink; same rule stated in §6.4.3.1)"],
  acc=["`ctest -L ue_pdcp` passes under `ue-asan`."])

I("P0-04", "Loopback harness: create and wire UE and gNB PDCP/RLC entities", "test pdcp rlc security M 38.322 38.323", "P0-02 P0-03 PREP-11",
  s="""Implement the reverse-loopback gtest fixture that connects UE-side and gNB-side PDCP+RLC entities in one process.""",
  ctx=LOOPBACK_CTX + """
The fixture skeleton in the planning documents is only a sketch: its test body is `SUCCEED()`, `timer_factory` is a
local in `SetUp()`, no keys are set and several method signatures differ from this tree (for example
`rlc_tx_upper_layer_data_interface::discard_sdu(pdcp_sn_start, block_size)`,
`pdcp_rx_upper_data_notifier::on_new_sdu(byte_buffer, bool integrity_verified)`,
`configure_security(security::sec_128_as_config, ...)`). Use the real headers.""",
  plan=[
      "Create `tests/unittests/ue/loopback/ue_gnb_loopback_fixture.h` deriving from `ue_deterministic_test` (@PREP-11).",
      "Adapters (all in the fixture header): PDCP TX -> RLC TX (`pdcp_tx_lower_notifier`), RLC RX -> PDCP RX (`rlc_rx_upper_layer_data_notifier`), RLC TX upper notifications -> PDCP TX (`rlc_tx_upper_layer_data_notifier` to `pdcp_tx_lower_interface::handle_transmit_notification` / `handle_delivery_notification`), capture sinks for delivered SDUs and for control notifications (protocol failure, integrity failure, max retx).",
      "Create two stacks, `ue` and `gnb`, each with one bearer (parametrised: SRB or DRB, AM or UM). The UE side uses @P0-02 and @P0-03; the gNB side uses the stock OCUDU factories and default configs.",
      "Security: build `sec_128_as_config` from fixed test keys (`tests/test_doubles/security/security_test_keys.h`), same keys both sides, and call `configure_security` on TX and RX of both PDCP entities with integrity and ciphering enabled as configured.",
      "Keep `timer_factory` objects as fixture members. All executors are `manual_task_worker`.",
      "Smoke test `ue_gnb_loopback_wiring_test`: fixture constructs and destroys cleanly for {SRB-AM, DRB-AM, DRB-UM} with no pending tasks left.",
  ],
  reuse=["`tests/unittests/pdcp/pdcp_rx_test_helpers.h`, `pdcp_tx_test_helpers.h` (patterns)", "`tests/unittests/rlc/rlc_rx_am_test.cpp` (patterns)"],
  out="Data transfer (added in @P0-05).",
  acc=["`ctest -L ue_loopback` passes under `ue-asan` and `ue-tsan`."])

I("P0-05", "Loopback harness: bidirectional MAC-grant pump with drop injection", "test rlc M 38.322", "P0-04",
  s="""Add the component that plays the role of MAC and radio between the two RLC entities.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Add class `loopback_link` to the fixture: for each direction it calls `rlc_tx_lower_layer_interface::pull_pdu(span<uint8_t>)` with a configurable grant size and passes the bytes to the peer `rlc_rx_lower_layer_interface::handle_pdu(byte_buffer_slice)`.",
      "Drop control: `drop_next(direction, n)`, `set_loss_rate(direction, p)` driven by the seeded test RNG, and counters of delivered/dropped PDUs.",
      "Extend `advance_ms()`: each millisecond tick timers, drain workers, then pump both directions until `get_buffer_state()` reports no pending bytes or a per-tick byte budget is exhausted (budget configurable to model limited grants). RLC status PDUs must flow through the same pump.",
      "Test `LoopbackLinkTest`: one SDU UE->gNB and one gNB->UE arrive intact without security; with `drop_next` the PDU is counted as dropped and is not delivered within the same tick.",
  ],
  reuse=["`tests/integrationtests/rlc/rlc_stress_test_mac.cpp` (grant emulation idea)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan` and `ue-tsan`; the tests contain real assertions on SDU content."])

I("P0-06", "Loopback test: PDCP ciphering and integrity (NEA2/NIA2) in both directions", "test pdcp security S 38.323 33.501", "P0-05",
  s="""Verify that a UE-direction PDCP entity interoperates with a gNB-direction entity when ciphering and integrity are active.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `tests/unittests/ue/loopback/ue_gnb_loopback_security_test.cpp`.",
      "SRB1 case (NIA2 + NEA2): send 10 SDUs of varying size UE->gNB and 10 gNB->UE; assert byte-exact delivery and `integrity_verified == true` on reception.",
      "DRB case (NEA2, integrity off and on): same checks with 12-bit and 18-bit SN.",
      "Negative control: configure the UE side with the gNB direction values on purpose and assert that reception fails (integrity failure for SRB, garbage payload for DRB without integrity). This proves the direction parameter is what makes it work.",
      "Tag tests with `OCUDU_TEST_REQUIREMENTS(\"UE-P0-06\")`.",
  ],
  spec=["TS 38.323 §5.8, §5.9", "TS 33.501 Annex D.2, D.3"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan`; the negative control fails as described."])

I("P0-07", "Loopback test: RLC AM retransmission under PDU loss", "test rlc S 38.322", "P0-05",
  s="""Verify RLC AM ARQ end-to-end between UE-side and gNB-side entities when PDUs are lost.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `ue_gnb_loopback_rlc_am_test.cpp`.",
      "Case 1: drop the first data PDU UE->gNB; advance virtual time past `t-PollRetransmit`; assert the SDU is delivered exactly once and a status PDU travelled gNB->UE.",
      "Case 2: drop a status PDU; assert recovery after the next poll.",
      "Case 3: random loss 10% both directions (seeded), 200 SDUs each way; assert in-order, duplicate-free delivery of all SDUs within a bounded virtual time.",
      "Case 4: drop the same PDU `maxRetxThreshold` times; assert `on_max_retx` is notified on the transmitting side.",
  ],
  spec=["TS 38.322 §5.3 (ARQ), §5.3.3 (polling), §5.3.4 (status reporting), §7.3 (timers)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan` and `ue-tsan`."])

I("P0-08", "Loopback test: RLC AM/UM segmentation and reassembly", "test rlc S 38.322", "P0-05",
  s="""Verify segmentation and reassembly across the UE/gNB loopback with grants smaller than the SDU.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `ue_gnb_loopback_rlc_segmentation_test.cpp`, parametrised over mode {AM 12-bit SN, AM 18-bit SN, UM 6-bit SN, UM 12-bit SN}.",
      "Send SDUs of 1500 bytes with grant sizes {20, 50, 100, 1500+header}; assert byte-exact reassembly in both directions.",
      "UM with one lost segment: the SDU is discarded after `t-Reassembly`, later SDUs are delivered.",
      "AM with one lost segment: only the missing segment is retransmitted (check retransmitted byte count is below the SDU size).",
  ],
  spec=["TS 38.322 §5.2.2 (UM), §5.2.3 (AM), §6.2.2 (PDU formats)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan`."])

I("P0-09", "Loopback test: PDCP discard timer and t-Reordering", "test pdcp S 38.323", "P0-05",
  s="""Verify PDCP timers in UE direction with virtual time.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `ue_gnb_loopback_pdcp_timers_test.cpp`.",
      "Discard timer: queue SDUs on the UE PDCP TX while the link pump is stopped; advance past `discardTimer`; assert RLC was asked to discard and the SDUs never arrive after the pump restarts.",
      "t-Reordering (UM bearer so RLC can deliver out of order): drop one PDCP PDU, deliver later ones; assert later SDUs are held, then delivered in order when the timer expires; assert immediate in-order delivery when nothing is lost.",
      "Run both cases in both directions.",
  ],
  spec=["TS 38.323 §5.3 (SDU discard), §5.2.2 (receive operation), §7.3 (timers)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan`."])

I("P0-10", "Loopback test: integrity failure on tampered PDU", "test pdcp security S 38.323", "P0-06",
  s="""Verify that tampered PDCP PDUs are rejected and reported.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Add a tamper hook to `loopback_link` that flips one bit of the next PDU (selectable: header, payload, MAC-I).",
      "SRB with NIA2: tampered PDU is not delivered and `on_integrity_failure()` is notified on the receiver; following PDUs are delivered.",
      "DRB with integrity enabled: same expectation. DRB without integrity: payload differs (document that this is expected).",
      "Use `tests/test_doubles/pdcp/pdcp_pdu_generator.h` to inject a PDU with an out-of-window COUNT and assert it is dropped.",
  ],
  spec=["TS 38.323 §5.9 (integrity verification failure handling)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan`."])

I("P0-11", "Loopback test matrix: algorithms x SN length x RLC mode", "test pdcp rlc security S 38.323 33.501", "P0-06 P0-08",
  s="""Run the basic transfer check over the full parameter matrix with `TEST_P`.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `ue_gnb_loopback_matrix_test.cpp` using `INSTANTIATE_TEST_SUITE_P` over: ciphering {NEA0, NEA1, NEA2, NEA3} x integrity {NIA0 (SRB only where permitted by the library), NIA1, NIA2, NIA3} x PDCP SN {12, 18} x RLC {AM, UM} x bearer {SRB1, DRB}. Skip combinations that are invalid (SRB always AM/12-bit) with an explicit filter function, not by silently passing.",
      "Each instance: 20 SDUs each way with 5% seeded loss on AM bearers; assert complete in-order delivery (AM) or loss-tolerant in-order delivery (UM).",
      "Print the parameter tuple in the test name (`PrintToStringParamName` style used in `tests/unittests/pdcp`).",
  ],
  reuse=["`tests/unittests/security/nea*_test_set.h`, `nia*_test_set.h` (algorithm coverage reference)"],
  spec=["TS 33.501 Annex D (NEA/NIA algorithms)"],
  acc=["All valid combinations pass under `ue-asan`; total runtime reported in the PR."])

I("P0-12", "SRB loopback with RRC ASN.1 round-trip", "test rrc pdcp rlc as-is S 38.331", "P0-05",
  s="""Verify that RRC messages encoded with the in-tree ASN.1 library survive the UE/gNB loopback and decode identically.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Test file `ue_gnb_loopback_rrc_test.cpp`.",
      "Standalone UPER round-trip (no bearer): `RRCSetupRequest` (UL-CCCH), `RRCSetup` (DL-CCCH), `RRCReconfiguration` (DL-DCCH), `UECapabilityInformation` (UL-DCCH): build, pack, unpack, compare with the JSON printer output of both objects.",
      "Over SRB1 loopback with NIA2/NEA2: UE sends `RRCSetupComplete` and `UECapabilityInformation`; gNB sends `RRCReconfiguration`; the receiver unpacks and the content matches.",
      "Take message builders from `tests/test_doubles/rrc/rrc_test_messages.h` / `rrc_packed_test_messages.h` where they exist; note in the PR which of them are written from the gNB point of view and needed adaptation.",
  ],
  reuse=["`include/ocudu/asn1/rrc_nr/*.h`", "`tests/test_doubles/rrc/`"],
  spec=["TS 38.331 §6.2.2 (message definitions), §8 (encoding)"],
  acc=["`ctest -L ue_loopback` passes under `ue-asan`."])

I("P0-13", "Nightly long-run loopback stress", "test rlc pdcp ci S 38.322", "P0-07 PREP-09",
  s="""Add a long randomised loopback run to the nightly workflow to catch leaks and window-stall bugs.""",
  ctx=LOOPBACK_CTX,
  plan=[
      "Executable `ue_gnb_loopback_stress` (`tests/integrationtests/ue/`): AM DRB, NEA2/NIA2, random SDU sizes 1 to 9000 bytes, random grant sizes, loss 0 to 20%, both directions, N SDUs configurable by argument (default 1e5); seeded RNG with the seed printed.",
      "Checks: all SDUs delivered in order exactly once; no growth of resident memory between 25% and 100% of the run beyond a small tolerance; no pending timers at the end.",
      "Wire into `ue_nightly.yml` (job `stress-loopback`) under ASan and under TSan; upload the log with the seed on failure.",
  ],
  reuse=["`tests/integrationtests/rlc/rlc_stress_test.cpp` (structure and traffic model)"],
  acc=["Manual dispatch of the nightly workflow runs the job successfully."])

I("P0-14", "Investigate PDCP RX max_count default and report upstream if confirmed", "research pdcp upstream S 38.323", "P0-03",
  s="""Determine whether PDCP RX uses TX COUNT limits by default and whether that is intended.""",
  ctx="""In `include/ocudu/pdcp/pdcp_config.h` the constants `pdcp_rx_default_max_count_notify` (0xc0000000) and
`pdcp_rx_default_max_count_hard` (0xd0000000) exist, but `pdcp_custom_config_base` initialises
`max_count = {pdcp_tx_default_max_count_notify, pdcp_tx_default_max_count_hard}` for both directions.""",
  plan=[
      "Trace where RX `max_count` is set (default builders, DU/CU config converters) and whether any path applies the RX constants.",
      "Write a unit test that constructs default RX config and checks the effective limits; decide expected values from TS 38.323 and TS 33.501 COUNT wrap-around guidance.",
      "If it is a defect: fix it in a separate commit labelled for upstream, add the test, and draft the upstream issue text in the PR description. If intended: document why in `docs/ue/audit/code-reaudit.md`.",
      "Ensure @P0-03 sets RX limits explicitly either way.",
  ],
  acc=["Finding documented; UE config no longer depends on the ambiguous default."])

I("P0-15", "Phase 0 exit review", "docs test S", "P0-06 P0-07 P0-08 P0-09 P0-10 P0-11 P0-12",
  s="""Confirm Phase 0 exit criteria and record what was learned before Phase 1 builds on it.""",
  plan=[
      "Run `ctest -L 'ue_loopback|ue_pdcp|ue_rlc'` under `ue-asan` and `ue-tsan`; record pass counts and wall time.",
      "Write `docs/ue/reports/phase0.md`: exit criteria table with one row each for (a) PDCP + security in both directions, per algorithm pair tested; (b) RLC AM segmentation, reassembly and ARQ retransmission driven by STATUS PDUs under loss; (c) RLC UM segmentation and reassembly, with lost segments discarded at reassembly (UM has no retransmission); (d) RRC ASN.1 round-trip. Also: OCUDU changes that were needed (expected: none) and upstream follow-ups, and measured test time versus the target (3 s for the label set).",
      "Security scope: TS 33.501 §5.2.2 and §5.2.3 require a UE to implement NEA0, 128-NEA1, 128-NEA2 and NIA0, 128-NIA1, 128-NIA2 (NEA3/NIA3 optional). List which of these the reused `lib/security` provides (`ciphering_engine_nea*`, `integrity_engine_*`) and which the loopback tests cover, and name the pair the MVP uses against the in-tree gNB and Open5GS.",
      "Build prerequisite: `lib/security` requires MbedTLS (`find_package(MbedTLS REQUIRED)`); record the MbedTLS version used in CI and state the requirement in `docs/ue/README.md` (or the build page if one exists).",
      "List gNB-specific assumptions found in reused libraries (log direction strings, ROHC direction check, F1-U related notifications) and whether each needs action in Phase 1.",
  ],
  acc=["Report merged; maintainer closes the milestone."])
