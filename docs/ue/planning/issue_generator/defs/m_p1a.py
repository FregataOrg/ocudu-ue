from .common import I

VL1_CTX = """The virtual L1 lets the full UE L2/L3 stack run against the real OCUDU gNB L2 without any PHY. On the gNB side it
takes the place of the PHY behind the FAPI boundary (same position as `lib/fapi_adaptor/phy_dummy/`); on the UE side it
implements `ue_l1_gateway` and drives `ue_l1_notifier`. FAPI types never leak into UE layers."""

MAC_REF = ["srsRAN 4G `srsue/src/stack/mac_nr/` (`mac_nr.cc`, `proc_ra_nr.cc`, `dl_harq_nr.cc`, `ul_harq_nr.cc`, `mux_nr.cc`, `demux_nr.cc`, `proc_bsr_nr.cc`, `proc_sr_nr.cc`) and `lib/src/mac/mac_sch_pdu_nr.cc`, `mac_rar_pdu_nr.cc` - AGPL"]
RRC_REF = ["UERANSIM `src/ue/rrc/` (`connection.cpp`, `idle.cpp`, `sysinfo.cpp`, `failures.cpp`) - AGPL",
           "srsRAN 4G `srsue/src/stack/rrc_nr/` (`rrc_nr.cc`, `rrc_nr_procedures.cc`) - AGPL"]

I("P1A-01", "Design: finalize UE L1/L2 interface v1 (`ue_l1_l2_interface.h`)", "docs l1-l2-if new M 38.321 38.213 scf-fapi", "PREP-04", design=True,
  s="""Turn `ue_l1_l2_interface_draft.md` into the reviewed header that both the virtual L1 (Phase 1) and the real UE PHY (Phase 2) implement.""",
  ctx="""The draft defines `ue_l1_gateway` (MAC/RRC -> L1) and `ue_l1_notifier` (L1 -> MAC/RRC) using OCUDU base types
(`slot_point`, `rnti_t`, `pci_t`, `subcarrier_spacing`, `byte_buffer`). The review found gaps that block MAC and RRC
work. This issue decides them; the result is a header plus a short design note.""",
  plan=[
      "Naming: use `ue_l1_gateway` and `ue_l1_notifier` everywhere (the draft also says `ue_l1_mac_notifier`). File: `include/ocudu/ue/l1_l2/ue_l1_l2_interface.h`, target `ocudu_ue_l1_l2` (header-only).",
      "DL HARQ information: decide between (a) a separate `on_dl_assignment` indication followed by `on_dl_pdsch`, or (b) one `ue_dl_pdsch_indication` carrying `harq_id`, `ndi`, `rv`, `tbs`, `harq_feedback_slot` and PUCCH resource. State where soft combining lives (L1) and where the new-data decision lives (MAC, TS 38.321 §5.3.2).",
      "Add cell search result reporting: `on_cell_search_result` with found cells or failure/timeout.",
      "`ue_mib_indication`: add SSB index, half-frame bit, SFN and k_SSB as decoded from the PBCH payload; keep the 24-bit MIB.",
      "Cell configuration: split into `ue_cell_common_config` (from MIB/SIB1: carrier, initial DL/UL BWP, TDD pattern, CORESET#0 / SearchSpace#0 indices, PDSCH/PUSCH time-domain allocation lists, DMRS-TypeA position, PUCCH common resources, RACH common) and `ue_cell_dedicated_config` (from RRCReconfiguration: C-RNTI, CORESETs, search spaces, PUCCH resources and `dl-DataToUL-ACK`, SR resources, PDSCH/PUSCH config). Reuse OCUDU structs from `include/ocudu/ran/**` (`bwp_configuration.h`, `pdcch/coreset.h`, `pdcch/search_space.h`, `prach/rach_config_common.h`, `pucch/pucch_configuration.h`, `tdd/`) instead of inventing fields.",
      "RACH: replace `msg1_subcarrier_spacing_khz` (cannot express 1.25/5 kHz) by OCUDU PRACH types; define how the RA occasion (s_id, t_id, f_id, carrier) used for RA-RNTI is agreed between MAC and L1.",
      "RAR-granted Msg3: MAC decodes the 27-bit RAR UL grant and requests the PUSCH itself; define the request fields needed (frequency/time allocation, MCS, TPC, hopping flag) and that `on_ul_grant` is used only for DCI-scheduled PUSCH.",
      "UCI: HARQ-ACK as a bit vector, SR as (resource id, positive/negative), PUCCH resource selection inputs; define behaviour when PUCCH and PUSCH fall in the same slot (UCI multiplexed on PUSCH) and reserve fields for CSI.",
      "Radio link monitoring: add `on_sync_status(in_sync | out_of_sync)` per indication period for N310/N311/T310.",
      "RNTI monitoring: make it a persistent configuration (`set_monitored_rntis`) rather than a per-slot request, unless a reason for per-slot is recorded.",
      "Timing contract: meaning of the slot in `on_slot_indication`, minimum lead time for TX requests, who applies k0/k1/k2 (L1 delivers absolute slots), threading (which calls arrive on the RT executor, which may be called from the control executor), and that RT calls must be allocation-free (`[[clang::nonblocking]]` in @P1A-29).",
      "Multi-cell readiness for handover (@P1C-02): add a cell handle to requests/indications or state why not needed.",
      "Record the virtual L1 hook level: FAPI (as planned, symmetric with Split 6). Note the alternative of hooking at `mac_cell_result_notifier` level as used by `tests/integrationtests/du_high/test_utils/du_high_ue_simulator.*`, and record how Phase 1 obtains grant/assignment parameters: default is to read them from FAPI PDSCH/PUSCH/PUCCH PDUs (including the optional `pdsch_context`), with DCI payload parsing deferred to @P2A-09.",
      "Deliver: the header, `docs/ue/design/l1-l2-interface.md` (decisions and rationale), and a compile-only test including the header.",
  ],
  reuse=["`include/ocudu/ran/**` configuration structs", "`include/ocudu/fapi/p7/messages/*.h` (to check that every needed parameter is obtainable in Phase 1)"],
  spec=["TS 38.321 §5.1, §5.3, §5.4 (what MAC needs from PHY)", "TS 38.213 §8 (random access), §9 (UCI reporting), §10.1 (PDCCH monitoring)", "TS 38.331 §5.3.10 (RLF related indications)", "SCF 222 (reference model only)"],
  acc=["Header and design note merged after maintainer review; every bullet above has a recorded decision.", "The header compiles standalone in `ue-asan`."])

I("P1A-02", "Design: UE executor and threading model", "docs build mac rlc M", "PREP-11", design=True,
  s="""Decide which UE component runs on which executor and how data crosses between the real-time slot path and the control path.""",
  ctx="""The implementation plan puts L1/MAC slot processing on a real-time executor and RLC/PDCP/RRC/NAS/TUN on non-real-time
executors. But building a UL MAC PDU inside the slot requires pulling RLC PDUs synchronously. OCUDU's gNB already
solves the mirror problem: MAC pulls from RLC TX in slot context (`rlc_tx_lower_layer_interface::pull_pdu`), while RLC's
upper side runs on the UE executor (`pcell_executor` vs `ue_executor` in `rlc_entity_creation_message`).""",
  plan=[
      "Write `docs/ue/adr/0003-threading-model.md`. Recommended baseline: executors `rt` (slot indication, MAC DL demux, UL mux incl. `pull_pdu`, HARQ, RA timing), `ctrl` (RRC, NAS, bearer management, timers), `ul_data` / `dl_data` (PDCP), `crypto`, `io` (TUN read/write). State the queue type between each pair (`task_executor::defer`, SPSC ring).",
      "Define which RLC/PDCP calls happen on which executor, mirroring the DU (`lib/du/du_high/` usage of `pcell_executor`/`ue_executor`), and how MAC DL delivers RLC PDUs without blocking the slot.",
      "Timer source: one `timer_manager` ticked every millisecond from the slot clock; state the rule for 30 kHz (two slots per tick).",
      "Reconfiguration safety: how RRC applies MAC/RLC changes without racing the slot path (dispatch to `rt` and wait for completion).",
      "Test mapping: all of the above run on `manual_task_worker` in unit tests (@PREP-11); TSan nightly runs use real threads.",
      "Add `include/ocudu/ue/stack/ue_executor_mapper.h` (interface returning the executors) with a manual-worker implementation for tests.",
  ],
  reuse=["`include/ocudu/support/executors/*`", "`include/ocudu/mac/mac_executor_mapper.h` (pattern)"],
  acc=["ADR merged; the executor mapper interface compiles and is used by the fixture in @P1A-10."])

I("P1A-03", "Virtual L1: FAPI adaptor skeleton and P5 handling", "feature virtual-l1 new M scf-fapi", "P1A-01",
  s="""Create `virtual_l1_fapi_adaptor`, which the gNB sees as its PHY, and make cell bring-up (P5) succeed.""",
  ctx=VL1_CTX,
  plan=[
      "New library `ocudu_ue_virtual_l1` (`lib/ue/virtual_l1/`, headers `include/ocudu/ue/virtual_l1/`). Class `virtual_l1_fapi_adaptor` implements `fapi_adaptor::phy_fapi_adaptor` with one `phy_fapi_sector_adaptor` per cell, structured like `lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_impl.*`.",
      "P5: implement the P5 sector adaptor accepting PARAM/CONFIG/START/STOP requests (`fapi::p5_requests_gateway`), storing the cell configuration (PCI, SCS, bandwidth, SSB, PRACH config, TDD pattern) in a `virtual_cell_state`, and answering through `fapi::p5_responses_notifier` like the dummy PHY does.",
      "Provide `ue_l1_gateway& attach_ue(ue_l1_notifier&)` returning the UE-side endpoint (single UE now; keep the API able to attach more).",
      "P7 entry points exist but only log (translation comes in @P1A-05, @P1A-06, @P1A-07).",
      "Factory + config struct mirroring `include/ocudu/fapi_adaptor/phy_dummy/phy_dummy_fapi_adaptor_config.h` (clock mode, `ul_indication_delay_slots`, `max_processing_delay_slots`).",
      "Unit test `virtual_l1_p5_test` (label `ue_vl1`): drive PARAM/CONFIG/START with FAPI message builders and assert the responses and stored cell state.",
  ],
  reuse=["`lib/fapi_adaptor/phy_dummy/*` (same license; copy/adapt structure)", "`include/ocudu/fapi/p5/*`", "`tests/unittests/fapi/` builders"],
  spec=["SCF 222 §2.1 (configuration procedures), §3.3 (configuration messages: §3.3.1 PARAM, §3.3.2 CONFIG, §3.3.4 START, §3.3.5 STOP) (reference)"],
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1A-04", "Virtual L1: shared slot clock for gNB and UE", "feature virtual-l1 new M scf-fapi", "P1A-03",
  s="""Drive gNB `SLOT.indication` and UE `on_slot_indication` from one clock with the same timing rules as the dummy PHY.""",
  ctx=VL1_CTX + """
`phy_dummy` supports two clock modes: `realtime` and `free_running` (advance when every sector has received the last
request of the previous slot via `p7_last_request_notifier`). It notifies slot indications `max_processing_delay_slots`
(default 6) ahead and delays UL indications by `ul_indication_delay_slots` (default 4).""",
  plan=[
      "Implement the slot clock in the P7 sector adaptor reusing the `phy_dummy` logic for both modes; add a third mode `manual` where a test calls `advance_slot()` (needed for deterministic unit and E2E tests).",
      "Define and document 'air time': the UE receives `on_slot_indication(n)` when slot n is on the air, i.e. after the gNB has produced its requests for slot n. Requests for slot n arrive at the adaptor earlier; buffer DL content per slot until its air time.",
      "UL indications for slot n are sent to the gNB at air time n + `ul_indication_delay_slots`.",
      "Late-request detection as in `phy_dummy` (configurable).",
      "Unit test: in `manual` mode step 100 slots; assert the gNB-side spy sees slot indications in order and the UE-side spy sees air-time slots with the configured offset; SFN wrap at 1024 frames handled.",
  ],
  reuse=["`lib/fapi_adaptor/phy_dummy/phy_dummy_fapi_p7_sector_adaptor.*`, `ul_slot_ind_context.h`"],
  acc=["`ctest -L ue_vl1` passes under `ue-asan` and `ue-tsan`."])

I("P1A-05", "Virtual L1 downlink: SSB/MIB and PDSCH payload delivery", "feature virtual-l1 new M scf-fapi 38.213", "P1A-04",
  s="""Translate gNB `DL_TTI.request` + `TX_DATA.request` into `on_mib_indication` and `on_dl_pdsch`.""",
  ctx=VL1_CTX,
  plan=[
      "SSB PDU (`include/ocudu/fapi/p7/messages/dl_ssb_pdu.h`): when the UE is searching or camped on this cell, deliver `ue_mib_indication` (PCI, MIB payload, SSB index, SFN/half-frame as defined in @P1A-01) at the SSB slot. `start_cell_search` succeeds on the first SSB of a matching cell and otherwise reports failure after a configurable number of slots.",
      "PDSCH PDU (`dl_pdsch_pdu.h`) + payload from `tx_data_request.h` matched by PDU index: at air time deliver `on_dl_pdsch` for RNTIs in the UE's monitored set (SI-RNTI, RA-RNTI, TC-RNTI, C-RNTI) with rx slot, TBS and the HARQ fields defined in @P1A-01 (source: PDSCH PDU codeword fields and the optional `pdsch_context` with HARQ id, k1 and new-data flag).",
      "Copy the payload into a `byte_buffer` owned by the indication; no reference to FAPI memory may survive the call.",
      "No error injection here (added by @P1A-08): `crc_ok` is always true.",
      "Unit tests: SSB -> MIB indication content; SIB1 PDSCH with SI-RNTI delivered only when monitored; C-RNTI PDSCH for another RNTI is not delivered; payload bytes equal the TX_DATA bytes.",
  ],
  reuse=["`include/ocudu/fapi/p7/messages/dl_tti_request.h`, `tx_data_request.h`", "`include/ocudu/ran/ssb/pbch_mib_pack.h`"],
  spec=["TS 38.213 §4.1 (cell search), §13 (Type0-PDCCH / SIB1 reception context)"],
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1A-06", "Virtual L1: UL grants and DL assignment parameters", "feature virtual-l1 new M scf-fapi 38.214", "P1A-04",
  s="""Give the UE MAC the scheduling information a real PHY would obtain from PDCCH: UL grants and the HARQ/feedback parameters of DL assignments.""",
  ctx=VL1_CTX + """
Approach is the one recorded in @P1A-01. Default (Phase 1): read parameters from FAPI PDUs instead of decoding DCI
payloads. `UL_TTI.request` PUSCH PDUs carry RNTI, allocation, MCS, HARQ id, new-data flag, RV and TBS; PUCCH PDUs tell
where HARQ-ACK/SR are expected.""",
  plan=[
      "PUSCH PDU (`ul_pusch_pdu.h`) for a monitored C-RNTI -> `on_ul_grant(ue_ul_grant_info)` with the absolute tx slot. Deliver it when the request reaches the adaptor so MAC has until air time to answer.",
      "Do not generate `on_ul_grant` for a PUSCH PDU addressed to a TC-RNTI with new data (that is the RAR-granted Msg3, which MAC schedules itself from the RAR grant); do generate it for TC-RNTI retransmissions.",
      "Keep the expected-PUSCH and expected-PUCCH PDUs per slot in a table for @P1A-07 to match UE transmissions against.",
      "PUCCH PDUs (`ul_pucch_pdu.h`, formats 0/1 first): expose to the UE side the slot and resource in which HARQ-ACK for a given PDSCH is expected, consistent with the `harq_feedback_slot` already given in `on_dl_pdsch` (assert they agree).",
      "Optional cross-check (debug builds): if `UL_DCI.request` / PDCCH PDU `context` is present, verify it agrees with the PDU-derived grant.",
      "Unit tests: grant fields equal the PUSCH PDU fields; Msg3 new-data PDU produces no grant; retransmission grant has `ndi` unchanged and the next RV.",
  ],
  reuse=["`include/ocudu/fapi/p7/messages/ul_tti_request.h`, `ul_pusch_pdu.h`, `ul_pucch_pdu.h`, `ul_dci_request.h`"],
  spec=["TS 38.214 §6.1 (PUSCH procedures)", "TS 38.213 §9.2.1 (PUCCH resource sets), §9.2.3 (UE procedure for reporting HARQ-ACK)"],
  out="DCI payload unpacking (@P2A-09).",
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1A-07", "Virtual L1 uplink: PRACH, PUSCH and PUCCH to FAPI indications", "feature virtual-l1 new M scf-fapi", "P1A-04 P1A-06",
  s="""Translate UE transmissions into the FAPI indications the gNB MAC expects.""",
  ctx=VL1_CTX,
  plan=[
      "`send_prach_tx` -> `RACH.indication` (`rach_indication.h`) for the occasion slot: preamble index, timing advance 0, configurable power/SNR. Reject (log + drop) a PRACH that does not fall on a configured occasion; use `include/ocudu/ran/prach/*` helpers to validate.",
      "`send_pusch_tx` -> match against the expected PUSCH PDU for (slot, RNTI). On match send `CRC.indication` (ok) and `RX_DATA.indication` with the payload; on parameter mismatch (TBS, HARQ id, allocation) log an error and send CRC failure. If the UE sends nothing for an expected PUSCH, send CRC failure (DTX) at the indication time.",
      "`send_pucch_tx` -> match against the expected PUCCH PDU; send `UCI.indication` (`uci_pucch_pdu_format_0_1.h`) with HARQ-ACK bits and SR; if nothing was sent, report DTX / no SR.",
      "All UL indications respect `ul_indication_delay_slots` from @P1A-04.",
      "Unit tests with a gNB-side spy implementing `fapi::p7_indications_notifier`: each mapping, the mismatch path and the DTX path.",
  ],
  reuse=["`include/ocudu/fapi/p7/p7_indications_notifier.h` and message headers", "`include/ocudu/ran/prach/prach_configuration.h`, `prach_occasion_mapping.h`"],
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1A-08", "Virtual L1: seeded BLER injection", "feature test virtual-l1 new S", "P1A-05 P1A-07",
  s="""Add a controllable channel error model so HARQ and RLC retransmissions can be exercised without a PHY.""",
  ctx=VL1_CTX,
  plan=[
      "Add `virtual_channel_config { double dl_bler; double ul_bler; uint64_t seed; }` and runtime setters; plus scripted hooks `drop_next_dl(rnti_type, n)`, `drop_next_ul(n)`, `drop_next_prach(n)`.",
      "DL: a dropped PDSCH is delivered with `crc_ok = false` and an empty payload. Model soft combining minimally: each retransmission of the same HARQ process draws independently (document the simplification).",
      "UL: a dropped PUSCH yields CRC failure; a dropped PRACH yields no RACH.indication. Optional `ack_to_nack` / `nack_to_ack` probabilities for PUCCH default to 0.",
      "Broadcast (SI-RNTI) is exempt unless explicitly enabled.",
      "Unit tests: with seed S and BLER 0.1 over 10000 PDUs the drop count is within 3 sigma and identical across two runs; scripted hooks drop exactly the requested PDUs.",
  ],
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1A-09", "Test double `fake_ue_l1` for MAC/RRC unit tests", "test l1-l2-if new S", "P1A-01",
  s="""Provide the scriptable L1 double used by all MAC and RRC unit tests (no gNB involved).""",
  ctx="""The skeleton in the planning documents only injects MIB and raw PDSCH. Unit tests also need SIB1, RAR, Msg4, grants,
sync status and assertion helpers.""",
  plan=[
      "Create `tests/test_doubles/ue/fake_ue_l1.h` implementing `ue_l1_gateway` from the final header (@P1A-01): record every request in typed logs (`prach_tx_log`, `pusch_tx_log`, `pucch_tx_log`, config calls).",
      "Injection helpers: `inject_mib`, `inject_sib1(bytes)`, `inject_rar(ra_rnti, rapid, ta, ul_grant, tc_rnti)`, `inject_dl_sch(rnti, harq fields, mac_pdu, crc_ok)`, `inject_ul_grant(...)`, `inject_sync_status(...)`, `tick_slot(slot)`.",
      "PDU builders for tests: RAR PDU and DL-SCH MAC PDU builders that wrap the in-tree gNB encoders (`lib/mac/mac_dl/rar_pdu_assembler.*`, `dl_sch_pdu_assembler.*`) or small local encoders if those cannot be instantiated standalone.",
      "Assertion helpers: `expect_prach(slot_range)`, `pop_pusch()`, `pop_pucch()`.",
      "Self-test `fake_ue_l1_test` covering each helper.",
  ],
  reuse=["`tests/test_doubles/mac/mac_test_messages.*`", "`tests/test_doubles/rrc/rrc_packed_test_messages.h` (SIB1 / RRCSetup bytes)"],
  acc=["`ctest -L ue_mac` runs the self-test and passes under `ue-asan`."])

I("P1A-10", "Virtual-slot test fixture for MAC/RRC (`ue_virtual_slot_test`)", "test mac rrc new S", "P1A-09 P1A-02",
  s="""Provide the fixture that advances slots and milliseconds deterministically for MAC and RRC tests.""",
  plan=[
      "Create `tests/test_doubles/ue/ue_virtual_slot_fixture.h` deriving from `ue_deterministic_test` (@PREP-11), parametrised by subcarrier spacing (15 and 30 kHz).",
      "`run_slots(n)`: for each slot call `fake_l1.tick_slot(slot)`, drain the `rt` worker, tick `timer_manager` once per millisecond boundary (every slot at 15 kHz, every second slot at 30 kHz; derive from the numerology, never hard-code), then drain control workers.",
      "`run_until(predicate, max_slots)` returning whether the predicate became true.",
      "Uses the executor mapper from @P1A-02 with manual workers.",
      "Self-test: a 10 ms timer started on the control executor fires after exactly 10 ms worth of slots for both numerologies.",
  ],
  acc=["`ctest -L ue_mac` passes under `ue-asan` for both numerologies."])

I("P1A-11", "UE MAC skeleton and interfaces", "feature mac new M 38.321", "P1A-01 P1A-02",
  s="""Create the UE MAC entity with its external interfaces and empty sub-components, so later issues fill in one procedure each.""",
  plan=[
      "Library `ocudu_ue_mac` (`lib/ue/mac/`, headers `include/ocudu/ue/mac/`).",
      "Public interfaces: `ue_mac` (factory `create_ue_mac(config, dependencies)`), implements `ue_l1_notifier`; `ue_mac_rrc_interface` (configure cell/RACH/logical channels/SR/BSR, start RA, reset, set C-RNTI) and `ue_mac_rrc_notifier` (RA completed/failed, C-RNTI assigned, CCCH SDU received via SRB0 path, PUCCH release, RA problem); logical channel plug points reusing OCUDU's `mac_sdu_rx_notifier` / `mac_sdu_tx_builder` (`include/ocudu/mac/mac_sdu_handler.h`) so RLC entities connect exactly as on the DU.",
      "Internal components as separate classes with headers only declaring the API used by this skeleton: `ue_mac_dl_demux`, `ue_mac_ul_mux`, `ue_mac_ra_procedure`, `ue_mac_dl_harq_entity`, `ue_mac_ul_harq_entity`, `ue_mac_bsr`, `ue_mac_sr`, `ue_mac_ta_timer`.",
      "Slot handling: `on_slot_indication` runs on the RT executor; everything it calls is allocation-free after configuration.",
      "MAC reset (TS 38.321 §5.12) entry point that later issues extend.",
      "Unit test `ue_mac_skeleton_test`: create/destroy, slot indications with no configuration cause no L1 requests.",
  ],
  reuse=["`include/ocudu/mac/mac_sdu_handler.h`", "`include/ocudu/ran/logical_channel/lcid.h`, `lcid_dl_sch.h`", "`include/ocudu/mac/mac_pdu_format.h`"],
  spec=["TS 38.321 §4.2 (MAC architecture), §5.12 (MAC reset)"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-12", "UE MAC DL: MAC PDU demultiplexing, RAR decoding and DL control elements", "feature mac new M 38.321", "P1A-11",
  s="""Decode received DL-SCH MAC PDUs and RAR PDUs and dispatch SDUs and control elements.""",
  plan=[
      "`ue_mac_dl_demux`: parse DL-SCH MAC subPDUs (R/F/LCID/L subheaders, 8/16-bit L, eLCID rejected for now); deliver SDUs to the logical channel's `mac_sdu_rx_notifier`; CCCH (LCID 0) SDU to RRC.",
      "Control elements: UE Contention Resolution Identity (pass to RA procedure), Timing Advance Command (apply through `ue_l1_gateway::set_timing_advance`, restart `timeAlignmentTimer`), DRX command and others: recognised by length and ignored with a debug log. Padding handled.",
      "RAR PDU decoder: subheaders with BI and RAPID, MAC RAR payload (TA command 12 bit, UL grant 27 bit, TC-RNTI). Return a typed structure.",
      "Robustness: every length is bounds-checked; malformed PDUs are dropped as a whole with a warning and never crash (this code is fuzzed in @P1A-28).",
      "Tests: encode with the in-tree gNB encoders (`lib/mac/mac_dl/dl_sch_pdu_assembler.*`, `rar_pdu_assembler.*`) or fixed vectors, decode, compare; truncated and oversized-L inputs are rejected.",
  ],
  reuse=["`lib/mac/mac_dl/dl_sch_pdu_assembler.cpp`, `rar_pdu_assembler.cpp` (the encoder side of the same formats, same license)", "`include/ocudu/ran/logical_channel/lcid_dl_sch.h`", "`tests/unittests/mac/dl_sch_pdu_assembler_test.cpp`, `mac_rar_pdu_assembler_test.cpp` (expected byte layouts)"],
  spec=["TS 38.321 §6.1.2 (MAC PDU DL-SCH), §6.1.3 (MAC CEs), §6.1.5 (MAC PDU RAR), §6.2.1 (LCID values), §6.2.2, §6.2.3 (RAR subheader/payload)"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-13", "UE MAC UL: MAC PDU multiplexing and logical channel prioritization", "feature mac new M 38.321", "P1A-11",
  s="""Build UL-SCH MAC PDUs for a given grant size from logical channels and control elements.""",
  plan=[
      "`ue_mac_ul_mux::build_pdu(grant_bytes, output span)`: order of inclusion per TS 38.321 §5.4.3.1.3: C-RNTI CE or UL-CCCH data, then BSR (except padding BSR), then logical channel data by priority, then padding BSR / padding.",
      "Logical channel prioritization with `priority`, `prioritisedBitRate` and `bucketSizeDuration` (token bucket Bj updated per slot/ms). Pull data via `mac_sdu_tx_builder::on_new_tx_sdu(span)` and buffer state via `on_buffer_state_update()`.",
      "Subheader encoding: 8- or 16-bit L chosen by SDU size; UL-CCCH uses the fixed-size LCIDs (48-bit CCCH for RRCSetupRequest).",
      "Runs on the RT path: no allocation; writes directly into the transport-block buffer.",
      "Tests: decode the produced PDU with the in-tree gNB decoder (`lib/mac/mac_ul/mac_ul_sch_pdu.*`) and compare; priority and PBR behaviour with two logical channels; exact-fit and one-byte-short grants; padding rules.",
  ],
  reuse=["`lib/mac/mac_ul/mac_ul_sch_pdu.cpp` (decoder of the same format, same license)", "`lib/mac/mac_ul/lcid_ul_sch.h`", "`tests/unittests/mac/mac_ul_pdu_test.cpp`"],
  spec=["TS 38.321 §5.4.3 (multiplexing and assembly), §6.1.2 (MAC PDU UL-SCH), §6.2.1"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-14", "UE MAC: 4-step contention-based random access", "feature mac new L 38.321 38.213", "P1A-12 P1A-13 P1A-10",
  s="""Implement the 4-step CBRA procedure from preamble selection to contention resolution.""",
  plan=[
      "`ue_mac_ra_procedure` state machine: idle -> preamble selected -> waiting for RAR (`ra-ResponseWindow`) -> Msg3 sent, `ra-ContentionResolutionTimer` running -> success / retry with backoff / failure after `preambleTransMax`.",
      "Resource selection: SSB-associated RA occasion and random preamble among the contention-based set (use `include/ocudu/ran/prach/*`: `prach_configuration.h`, `ssb_to_ro_mapping.h`, `prach_occasion_mapping.h`). Compute RA-RNTI from the occasion (`ra_helper.h`). Power ramping counters maintained even though the virtual L1 ignores power.",
      "RAR handling: match RAPID; apply TA; store TC-RNTI; apply Backoff Indicator; decode the 27-bit UL grant into PUSCH parameters (frequency/time allocation, MCS, TPC, CSI request) and request Msg3 on the correct slot (k2 + delta per TS 38.213 §8.3; use `include/ocudu/ran/pusch/pusch_time_domain_resource.h`).",
      "Msg3 content: CCCH SDU from RRC (initial access) or C-RNTI CE (when already having a C-RNTI). Keep the first 48 bits of the CCCH SDU for contention resolution.",
      "Contention resolution: Msg4 with matching UE Contention Resolution Identity -> promote TC-RNTI to C-RNTI and notify RRC; mismatch or timer expiry -> back off and retry. Msg3 HARQ retransmissions restart the timer.",
      "Timers are driven by slots/virtual time only.",
      "Tests with `fake_ue_l1` (@P1A-09): success path; no RAR -> retransmit preamble after the window; RAR with other RAPID ignored; contention resolution mismatch; `preambleTransMax` reached -> failure notification; backoff applied.",
  ],
  reuse=["`include/ocudu/ran/prach/*`", "`lib/mac/mac_dl/rar_pdu_assembler.cpp` and `lib/scheduler` RA handling as the network-side mirror", "`include/ocudu/mac/ue_con_res_id.h`"],
  spec=["TS 38.321 §5.1 (all subclauses), §5.2 (maintenance of UL time alignment)", "TS 38.213 §8.1 to §8.4", "TS 38.211 §6.3.3.2 (PRACH occasions)"],
  ref=MAC_REF,
  out="2-step RA, contention-free RA (@P1C-05), beam failure recovery.",
  acc=["`ctest -L ue_mac` passes under `ue-asan`; each listed scenario is a separate test."])

I("P1A-15", "UE MAC: DL HARQ entity and HARQ-ACK feedback", "feature mac new M 38.321 38.213", "P1A-12",
  s="""Handle DL assignments per HARQ process and report HARQ-ACK on PUCCH.""",
  plan=[
      "`ue_mac_dl_harq_entity` with up to 16 processes: per reception decide new transmission vs retransmission from NDI toggle (and the broadcast / TC-RNTI special cases), track whether the TB was already decoded, deliver a successfully decoded TB to the demux exactly once.",
      "Feedback: for each PDSCH with a feedback slot, schedule ACK/NACK; at that slot issue one `send_pucch_tx` aggregating the bits due (type-1 style ordering by reception order is sufficient for the single-cell MVP; document the limitation).",
      "No feedback for SI-RNTI and RA-RNTI PDSCH; Msg4 (TC-RNTI) is acknowledged only when contention resolution succeeds.",
      "`timeAlignmentTimer` not running -> no PUCCH transmission.",
      "Tests: new data ACK; CRC failure NACK then retransmission ACK and single delivery; duplicate retransmission after success is ACKed and not delivered again; two PDSCH mapped to the same feedback slot give two bits in order.",
  ],
  spec=["TS 38.321 §5.3.1, §5.3.2 (DL-SCH data transfer, HARQ operation)", "TS 38.213 §9.1 (HARQ-ACK codebook), §9.2.3"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-16", "UE MAC: UL HARQ entity", "feature mac new M 38.321", "P1A-13",
  s="""Handle UL grants per HARQ process: new transmissions and retransmissions.""",
  plan=[
      "`ue_mac_ul_harq_entity` with up to 16 processes: on a grant with toggled NDI obtain a new PDU from the mux (@P1A-13) sized to the grant TBS and store it; on a grant with the same NDI retransmit the stored PDU with the indicated RV.",
      "Issue `send_pusch_tx` for the grant's absolute slot with the parameters from `ue_ul_grant_info`.",
      "Msg3 buffer handling for RA (new transmission from RAR grant, retransmission by TC-RNTI grant).",
      "Skip the grant (no transmission) only where TS 38.321 §5.4.3.1.3 allows; default is to send padding/BSR.",
      "TB buffers are preallocated per process (max TBS for the configured bandwidth).",
      "Tests: new data then retransmission keeps identical bytes and RV sequence from the grants; NDI toggle flushes; grant larger/smaller than pending data.",
  ],
  spec=["TS 38.321 §5.4.1 (UL grant reception), §5.4.2 (HARQ operation)"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-17", "UE MAC: buffer status reporting", "feature mac new S 38.321", "P1A-13",
  s="""Implement BSR triggering and encoding.""",
  plan=[
      "`ue_mac_bsr`: regular BSR (new data for a higher-priority LCG or first data), periodic BSR (`periodicBSR-Timer`), `retxBSR-Timer`, padding BSR; LCG mapping from logical channel configuration.",
      "Formats: Short, Long, Short Truncated, Long Truncated; buffer size index tables from `include/ocudu/ran/logical_channel/bsr_format.h` (reuse; add the reverse mapping bytes -> index if only index -> bytes exists).",
      "Expose `bool regular_bsr_pending()` for SR triggering (@P1A-18) and a hook for the mux to fetch the BSR CE to include.",
      "Tests: decode produced CEs with the in-tree gNB decoder (`lib/mac/mac_ul/ul_bsr.*`); each trigger; timer behaviour with virtual time; cancellation when the PDU carries all pending data.",
  ],
  reuse=["`include/ocudu/ran/logical_channel/bsr_format.h`", "`lib/mac/mac_ul/ul_bsr.cpp` (decoder mirror)", "`include/ocudu/mac/bsr_config.h`"],
  spec=["TS 38.321 §5.4.5, §6.1.3.1"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-18", "UE MAC: scheduling request", "feature mac new S 38.321", "P1A-17",
  s="""Trigger and transmit scheduling requests, falling back to random access when SR is not available or exhausted.""",
  plan=[
      "`ue_mac_sr`: SR pending when a regular BSR is triggered and no UL-SCH resource is available; transmit on the next SR occasion (periodicity/offset from `SchedulingRequestResourceConfig`, see `include/ocudu/ran/sr_configuration.h`) through `send_pucch_tx` with the SR flag; `sr-ProhibitTimer`; `SR_COUNTER` up to `sr-TransMax`.",
      "On `sr-TransMax` reached or no SR resource configured: notify RRC to release PUCCH/SRS, clear grants, start random access (@P1A-14).",
      "Cancel pending SR when a MAC PDU with the BSR covering the data is transmitted.",
      "SR and HARQ-ACK in the same slot go out in one PUCCH request (coordinate with @P1A-15).",
      "Tests: SR sent at the right occasion; prohibit timer; RA fallback after max; cancellation on grant.",
  ],
  spec=["TS 38.321 §5.4.4", "TS 38.213 §9.2.4"],
  ref=MAC_REF,
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1A-19", "UE RRC skeleton and state machine", "feature rrc new M 38.331", "P1A-02",
  s="""Create the UE RRC entity with states, message routing and the interfaces to MAC, RLC/PDCP, L1 and NAS.""",
  plan=[
      "Library `ocudu_ue_rrc` (`lib/ue/rrc/`, headers `include/ocudu/ue/rrc/`). States `RRC_IDLE`, `RRC_CONNECTED`, `RRC_INACTIVE` (declared, transitions into it rejected for now).",
      "Interfaces: `ue_rrc_nas_interface` / `ue_rrc_nas_notifier` (connection request with establishment cause and initial NAS PDU, UL/DL NAS transport, connection released, security keys from NAS); `ue_rrc_mac_notifier` implementation; bearer manager that owns SRB/DRB entities (PDCP via @P0-03, RLC via @P0-02) and connects them to MAC logical channels.",
      "Message routing: decode BCCH-BCH, BCCH-DL-SCH, DL-CCCH, DL-DCCH with `rrc_nr_asn1`; dispatch to procedure objects; unknown or undecodable messages are logged and dropped.",
      "Procedure framework: one class per procedure with explicit states and timers on the control executor (plain state machines or the coroutine utilities in `include/ocudu/support/async/`, decide once here and use consistently).",
      "RRCRelease handling: go to IDLE, release bearers, MAC reset, notify NAS (TS 38.331 §5.3.8.3 reception of RRCRelease, §5.3.11 UE actions upon going to RRC_IDLE; without redirection/suspend).",
      "Unit test: entity creation; RRCRelease in CONNECTED leads to IDLE and to the release notifications.",
  ],
  reuse=["`include/ocudu/asn1/rrc_nr/*.h`", "`lib/rrc/ue/` (network-side procedures: structure and ASN.1 handling patterns, same license)"],
  spec=["TS 38.331 §4.2.1 (UE states and state transitions), §5.3.8 (RRC connection release), §5.3.11 (UE actions upon going to RRC_IDLE)", "TS 38.300 §7 (RRC overview)"],
  ref=RRC_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-20", "UE RRC: MIB/SIB1 acquisition and cell configuration", "feature rrc new M 38.331 38.304 38.213", "P1A-19 P1A-09",
  s="""Acquire MIB and SIB1, decide whether to camp, and configure L1 and MAC with the common cell configuration.""",
  plan=[
      "On request from NAS/upper control: `start_cell_search`; on `on_mib_indication` decode MIB (`asn1::rrc_nr::mib_s`), check `cellBarred`, derive CORESET#0/SearchSpace#0 parameters and configure L1 to receive SIB1 (SI-RNTI).",
      "Decode SIB1 (`BCCH-DL-SCH-Message`): PLMN list, TAC, cell identity, `servingCellConfigCommonSIB` (initial DL/UL BWP, RACH-ConfigCommon, PUSCH/PUCCH/PDSCH common config, TDD pattern), `ue-TimersAndConstants` (T300, T301, T310, N310, T311, N311, T319), `cellSelectionInfo`.",
      "Minimal cell selection: suitable if not barred, PLMN matches the configured one and the S criterion passes with the measured RSRP (TS 38.304 §5.2.3.2); otherwise report failure.",
      "Convert to the structs defined in @P1A-01 and call `configure_cell` / `configure_rach` on L1 and the MAC common configuration. Write the converters as free functions in `lib/ue/rrc/converters/` with unit tests of their own.",
      "Tests: MIB+SIB1 bytes from `tests/test_doubles/rrc/rrc_packed_test_messages.h` or built with the in-tree SIB1 packer lead to the expected L1/MAC configuration; barred cell and PLMN mismatch are rejected; SIB1 timeout reported.",
  ],
  reuse=["`lib/du/du_high/du_manager/converters/asn1_sys_info_packer.*` (builds the SIB1 the UE must parse; mirror it)", "`include/ocudu/ran/pdcch/pdcch_type0_css_coreset_config.h`, `pdcch_type0_css_occasions.h`", "`include/ocudu/ran/ssb/pbch_mib_message.h`"],
  spec=["TS 38.331 §5.2.2 (SI acquisition), §6.2.2 (MIB, SIB1), §6.3.2 (ServingCellConfigCommonSIB)", "TS 38.304 §5.2.3 (cell selection)", "TS 38.213 §13"],
  ref=RRC_REF,
  out="Other SIBs, cell reselection, multi-PLMN selection.",
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-21", "UE RRC: connection establishment", "feature rrc new M 38.331", "P1A-20 P1A-14",
  s="""Implement RRCSetupRequest / RRCSetup / RRCSetupComplete and RRCReject handling.""",
  plan=[
      "On NAS request: apply default SRB0/CCCH configuration, build `RRCSetupRequest` (ue-Identity: random 39-bit value or ng-5G-S-TMSI-Part1; establishmentCause from NAS), start T300, hand the UL-CCCH PDU to MAC and trigger random access.",
      "On `RRCSetup`: stop T300; apply `radioBearerConfig` (SRB1) and `masterCellGroup` (CellGroupConfig: RLC bearer for SRB1, MAC cell group config, physical cell group config, SpCell dedicated config) through converters in `lib/ue/rrc/converters/`; enter CONNECTED; send `RRCSetupComplete` with selectedPLMN-Identity, the dedicated NAS message and optional ng-5G-S-TMSI part 2 / registeredAMF.",
      "On `RRCReject`: stop T300, start T302 if waitTime given, inform NAS.",
      "T300 expiry: reset MAC, release, inform NAS of failure (TS 38.331 §5.3.3.7).",
      "Tests with `fake_ue_l1`: full success path checking each message's content; reject path; T300 expiry.",
  ],
  reuse=["`lib/rrc/ue/procedures/rrc_setup_procedure.*` (network side, same license)", "`lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.*` (builds the CellGroupConfig the UE must parse)", "`lib/du/du_high/du_manager/converters/rlc_config_helpers.*`"],
  spec=["TS 38.331 §5.3.3 (RRC connection establishment), §9.1.1.2 (specified CCCH configuration), §9.2.1 (default SRB configurations), §9.2.2 (default MAC cell group configuration: confirm)"],
  ref=RRC_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-22", "UE RRC: AS security activation", "feature rrc security new M 38.331 33.501", "P1A-21",
  s="""Handle SecurityModeCommand: derive AS keys, verify integrity, activate ciphering and integrity on SRBs.""",
  plan=[
      "Obtain K_gNB from NAS through the interface defined in @P1A-19 (tests inject a fixed key; real derivation arrives with @P1B-06).",
      "On `SecurityModeCommand`: read the selected algorithms; derive K_RRCint, K_RRCenc, K_UPint, K_UPenc with the in-tree functions (`generate_k_rrc`, `generate_k_up` in `include/ocudu/security/security.h`); configure PDCP SRB1 integrity so that this message's MAC-I is verified; on success send `SecurityModeComplete` integrity-protected and unciphered, then enable ciphering for subsequent messages (order per TS 38.331 §5.3.4.3).",
      "On integrity failure: keep the previous configuration and send `SecurityModeFailure`.",
      "Unsupported algorithm -> `SecurityModeFailure`.",
      "Tests: loop against a gNB-side PDCP (fixture from @P0-04) so that MAC-I and ciphering are checked by the real peer implementation; success path for NIA2/NEA2 and NIA1/NEA0; wrong key -> failure message.",
  ],
  reuse=["`include/ocudu/security/security.h`", "`lib/rrc/ue/rrc_ue_security_helpers.*` (network side, same license)"],
  spec=["TS 38.331 §5.3.4", "TS 33.501 §6.7.4 (AS security mode command procedure), Annex A.8"],
  ref=RRC_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-23", "UE RRC: UE capability transfer", "feature rrc new S 38.331 38.306", "P1A-21",
  s="""Answer UECapabilityEnquiry with a minimal, truthful UECapabilityInformation.""",
  plan=[
      "Capability configuration struct (bands, bandwidths, SCS, 1 layer DL/UL, modulation orders, PDCP/RLC parameters) loaded from the UE configuration; defaults describe exactly what the MVP implements.",
      "On `UECapabilityEnquiry` with `rat-Type nr`: apply the requested band filter (`FreqBandList`), build `UE-NR-Capability` (plus `UE-CapabilityRAT-ContainerList`) and send `UECapabilityInformation` on SRB1.",
      "Mandatory-without-signalling features are not signalled; do not advertise features that are not implemented (carrier aggregation, MIMO layers > 1, etc.).",
      "Tests: enquiry -> information decodes with the in-tree network-side code path (`include/ocudu/rrc/ue_cap_utils.h`, `rrc_ue_capabilities.h`) and yields the configured capabilities; band filter respected.",
  ],
  reuse=["`include/ocudu/asn1/rrc_nr/ue_cap.h`", "`lib/rrc/ue/procedures/rrc_ue_capability_transfer_procedure.*` (network side)"],
  spec=["TS 38.331 §5.6.1, §6.3.3 (UE capability IEs)", "TS 38.306 §4.1, §4.2", "TS 38.508-1 §4.6.1 (contents of RRC messages: UECapabilityEnquiry, UECapabilityInformation), §4.6.4 (UE capability information elements), as a sanity reference"],
  ref=RRC_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-24", "UE RRC: reconfiguration with SRB2 and DRB setup", "feature rrc new L 38.331", "P1A-22",
  s="""Handle RRCReconfiguration that adds SRB2 and one DRB and applies dedicated MAC/PHY configuration.""",
  plan=[
      "Process `RRCReconfiguration` (non-handover): `radioBearerConfig` (srb-ToAddModList, drb-ToAddModList with `pdcp-Config`, `sdap-Config`, `cnAssociation`), `masterCellGroup` (rlc-BearerToAddModList, mac-CellGroupConfig with BSR/SR/PHR config and TAG, physicalCellGroupConfig, spCellConfigDedicated), `dedicatedNAS-MessageList` (forward each to NAS in order).",
      "Converters ASN.1 -> `pdcp_config` (via @P0-03 helpers), `rlc_config`, MAC logical channel config, and the L1 dedicated configuration from @P1A-01. Each converter is a pure function with its own tests.",
      "Create bearers through the bearer manager (@P1A-19); configure security on new PDCP entities with the active keys; DRB default is RLC AM, PDCP 12- or 18-bit SN. Pass `sdap-HeaderUL`/`sdap-HeaderDL` to SDAP (@P1A-26) instead of assuming either value: a conformant network sets the UL header on the default DRB, the in-tree gNB configures none.",
      "Release lists (`srb/drb-ToReleaseList`, `rlc-BearerToReleaseList`) handled.",
      "Send `RRCReconfigurationComplete` on SRB1. Inability to comply -> re-establishment trigger (TS 38.331 §5.3.5.8.2); for now report failure to the control layer and log.",
      "Tests: a reconfiguration built with the in-tree DU/CU converters yields the expected bearer set and configurations; DRB data flows through the loopback peer after setup; release list removes the bearer.",
  ],
  reuse=["`lib/du/du_high/du_manager/converters/asn1_rrc_config_helpers.*`, `rlc_config_helpers.*` (network-side builders to mirror)", "`lib/rrc/ue/procedures/rrc_reconfiguration_procedure.*`", "`include/ocudu/asn1/rrc_nr/cell_group_config.h`, `radio_bearer_cfg.h`"],
  spec=["TS 38.331 §5.3.5 (5.3.5.3, 5.3.5.5, 5.3.5.6), §6.3.2 (CellGroupConfig, RadioBearerConfig)"],
  ref=RRC_REF,
  out="reconfigurationWithSync (@P1C-04), measurement configuration (@P1C-03), SCell handling.",
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-25", "UE RRC: timers, radio link failure and re-establishment", "feature rrc new M 38.331", "P1A-21",
  s="""Detect radio link failure and perform RRC re-establishment or return to idle.""",
  plan=[
      "RLM counters: N310 consecutive out-of-sync -> start T310; N311 in-sync -> stop T310; T310 expiry -> RLF. Inputs from `on_sync_status` (@P1A-01).",
      "Other RLF triggers: RLC max retransmissions (`on_max_retx`), MAC random access problem, PDCP integrity failure on SRB.",
      "On RLF with AS security active: start T311, perform cell selection, send `RRCReestablishmentRequest` (c-RNTI, physCellId, shortMAC-I computed per TS 38.331 §5.3.7.4 with K_RRCint), T301; on `RRCReestablishment` derive new keys with NCC (`generate_k_ng_ran_star`), resume SRB1, send `RRCReestablishmentComplete`. On `RRCSetup` instead: fall back to setup.",
      "On RLF without AS security, T311/T301 expiry or failure: go to IDLE and inform NAS with cause.",
      "Tests with virtual time: out-of-sync burst shorter than N310 does nothing; T310 expiry triggers re-establishment; successful re-establishment against the loopback peer; T311 expiry -> IDLE.",
  ],
  reuse=["`lib/rrc/ue/procedures/rrc_reestablishment_procedure.*` (network side)", "`include/ocudu/security/security.h` (`generate_k_ng_ran_star`)", "`tests/unittests/security/k_gnb_star_gen_helper.cpp`"],
  spec=["TS 38.331 §5.3.10 (RLF), §5.3.7 (re-establishment), §7.1 (timers), §7.3 (constants)", "TS 33.501 §6.11 (security handling for RRC connection re-establishment), Annex A.11"],
  ref=RRC_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1A-26", "Minimal UE SDAP (default DRB, SDAP header as configured)", "feature sdap adapt S 37.324", "P1A-24",
  s="""Provide the SDAP layer for the MVP: one PDU session, one default DRB, SDAP headers added and removed as configured by RRC.""",
  ctx="""The in-tree `lib/sdap` lives in the CU-UP namespace, is a pass-through and logs fixed 'DL'/'UL' for TX/RX from the gNB view.
The default DRB always carries the UL SDAP header: TS 37.324 §5.2.1 NOTE 2, and the `sdap-HeaderUL` field description of `SDAP-Config` in TS 38.331 (the network sets it to present when `defaultDRB` is true). The in-tree OCUDU gNB does not follow this: `set_rrc_sdap_config()` in `lib/cu_cp/up_resource_manager/up_resource_manager_helpers.cpp` sets `defaultDRB` true with both headers absent. The UE must therefore work with both configurations; the in-tree gNB exercises only the header-less one.
The MVP needs only one default DRB. Multiple DRBs and reflective QoS are deferred.""",
  plan=[
      "Library `ocudu_ue_sdap` (`lib/ue/sdap/`): `ue_sdap_entity` per PDU session with `handle_ul_sdu(qfi, byte_buffer)` -> PDCP TX of the mapped DRB and `handle_dl_pdu(drb_id, byte_buffer)` -> upper layer (TUN).",
      "Configuration from `sdap-Config` in RRC (@P1A-24): `pdu-Session`, `defaultDRB`, `mappedQoS-FlowsToAdd/ToRelease`, `sdap-HeaderUL`, `sdap-HeaderDL`. An UL SDU whose QFI has no stored mapping goes to the default DRB (TS 37.324 §5.2.1). The header fields cannot change after the DRB is established (TS 38.331): reject a reconfiguration that changes them for an existing DRB.",
      "UL (TS 37.324 §5.2.1): with `sdap-HeaderUL` present, prepend the 1-byte UL data PDU header (§6.2.2.3: D/C = 1, R = 0, QFI); otherwise send the SDU unchanged (§6.2.2.1).",
      "DL (TS 37.324 §5.2.2): with `sdap-HeaderDL` present, parse and remove the 1-byte DL data PDU header (§6.2.2.2: RDI, RQI, QFI); RDI and RQI handling (reflective QoS, §5.3.2, §5.4) is out of scope, so count and log PDUs with RDI or RQI set and deliver the SDU. Otherwise deliver the PDU unchanged.",
      "Field layouts are figures in the specification (Figures 6.2.2.2-1 and 6.2.2.3-1) and do not survive the text extraction; read them in the PDF.",
      "Decide in the PR whether to wrap `lib/sdap` or implement the thin mapping directly; if wrapping, do not change `lib/sdap`.",
      "Tests: UL with header present (byte 0 has D/C = 1, R = 0 and the QFI); UL with header absent (unchanged); DL with header (removed; RDI/RQI counted); DL without header (unchanged); unmapped QFI goes to the default DRB; a header change on an existing DRB is rejected.",
  ],
  reuse=["`include/ocudu/sdap/sdap.h`, `sdap_config.h`"],
  spec=["TS 37.324 §5.2.1, §5.2.2 (data transfer), §6.2.2 (data PDU formats), §6.3 (fields)", "TS 38.331 §6.3.2 `SDAP-Config` field descriptions"],
  out="Multiple DRBs, reflective QoS (RDI/RQI actions), end-marker control PDU.",
  acc=["`ctest -L '^ue_sdap$'` passes under `ue-asan`.",
       "Both configurations are covered: headers absent (in-tree gNB) and UL header present on the default DRB."])

I("P1A-27", "Fuzzer: UE RRC downlink message decoding", "test rrc new S 38.331", "P1A-20",
  s="""Fuzz the UE RRC entry points that parse network-originated bytes.""",
  plan=[
      "Add `tests/fuzz/ue/rrc/ue_rrc_dl_decoder_fuzzer.cpp` following the conventions of `tests/fuzz/rrc/rrc_ue_fuzzer.cpp` and `tests/fuzz/README.md` (libFuzzer entry point, `ENABLE_FUZZTESTS`).",
      "First input byte selects the channel (BCCH-BCH, BCCH-DL-SCH, DL-CCCH, DL-DCCH); the rest is the encoded message fed into the same handler functions the UE RRC uses (decode plus converters from @P1A-20; later issues extend the harness to their handlers).",
      "Seed corpus from `tests/test_doubles/rrc/rrc_packed_test_messages.h` via a `seeds.py` like the existing fuzzers.",
      "Add the fuzzer to `tests/fuzz/run_fuzzers.sh` usage; PR CI runs it 30 s; enable the `fuzz-long` nightly job.",
  ],
  reuse=["`tests/fuzz/rrc/*`, `tests/fuzz/gen_corpus.py`"],
  acc=["30 s run under the `ue-fuzz` preset finds no crash; a deliberately planted out-of-bounds read is found (show in the PR, then remove)."])

I("P1A-28", "Fuzzer: UE MAC downlink demultiplexing and RAR decoding", "test mac new S 38.321", "P1A-12",
  s="""Fuzz the MAC parsers that handle network-originated PDUs.""",
  plan=[
      "Add `tests/fuzz/ue/mac/ue_mac_dl_demux_fuzzer.cpp`: first byte selects {DL-SCH PDU, RAR PDU}; remaining bytes are the PDU passed to the decoders from @P1A-12 with sink notifiers.",
      "Seed corpus generated from the unit-test vectors of @P1A-12.",
      "Hook into PR CI (30 s) and the nightly `fuzz-long` job.",
  ],
  reuse=["`tests/fuzz/README.md` conventions"],
  acc=["30 s run under `ue-fuzz` finds no crash, leak or UBSan report."])

I("P1A-29", "Real-time safety: nonblocking annotations and RTSan gate", "test infra mac ci S", "P1A-11 PREP-07",
  s="""Mark the UE slot path as real-time and make CI fail when it allocates or locks.""",
  plan=[
      "Annotate with `[[clang::nonblocking]]` (behind a macro, e.g. `OCUDU_UE_RT`, that expands to nothing on compilers without support): `ue_l1_notifier` slot/indication handlers in MAC, UL mux build path, HARQ entities, and the virtual L1 UE-side calls.",
      "Where logging or assertions are unavoidable use the existing `OCUDU_RTSAN_SCOPED_DISABLER` pattern (`include/ocudu/support/ocudu_assert.h`) and justify each use in a comment.",
      "Add tests with label `ue_rtsan` that run a configured MAC through 1000 slots of mixed DL/UL traffic.",
      "Add job `rtsan` (clang, preset `ue-rtsan`, `ctest -L ue_rtsan`) to `ue_pr.yml` as a required check.",
  ],
  acc=["`ctest -L ue_rtsan` passes under `ue-rtsan`; a planted `std::vector::push_back` in the slot path makes it fail (show in the PR, then remove)."])

I("P1A-30", "Integration: random access to RRCSetupComplete against OCUDU DU-high and CU-CP over virtual L1", "test virtual-l1 mac rrc new L", "P1A-08 P1A-21",
  s="""First end-to-end proof: the UE L2/L3 connects to the real gNB L2/L3 in one process through the virtual L1.""",
  ctx=VL1_CTX + """
`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.*` already runs DU-high and CU-CP in one process with manual
workers, but its PHY stand-in (`phy_test_dummy`) hooks at the MAC result interface, not at FAPI. This fixture must put
the MAC-FAPI adaptor and the virtual L1 underneath DU-high, as `lib/du/du_high/o_du_high_impl.cpp` and
`apps/units/flexible_o_du/split_helpers/fapi_dummy/` do for the dummy PHY.""",
  plan=[
      "Create `tests/integrationtests/ue/ue_gnb_vl1_fixture.{h,cpp}`: DU-high + CU-CP (+ mock AMF from `tests/unittests/cu_cp/test_doubles/mock_amf.*` for NG setup) wired as in `du_high_cu_test_simulator`, with MAC-FAPI adaptor and `virtual_l1_fapi_adaptor` in `manual` clock mode; the UE stack (MAC, RLC, PDCP, RRC with a stub NAS) attached to it. One method `run_slots(n)` advances both sides.",
      "Test `ue_gnb_vl1_rrc_setup_test` (label `ue_e2e_vl1`): UE acquires MIB/SIB1, performs random access, completes RRC setup; assert the CU-CP side received `RRCSetupComplete` (an Initial UE Message reaches the mock AMF) and the UE is CONNECTED with a C-RNTI equal to the one the DU allocated.",
      "Variant with 10% DL/UL BLER (@P1A-08): setup still completes within a bounded number of slots.",
      "Record wall time; target below 5 s under ASan.",
  ],
  reuse=["`tests/integrationtests/du_high_cu/du_high_cu_test_simulator.*`", "`tests/integrationtests/du_high/test_utils/du_high_worker_manager.*`", "`tests/unittests/cu_cp/test_doubles/mock_amf.*`", "`lib/du/du_high/o_du_high_impl.cpp` (FAPI wiring)"],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan` and `ue-tsan`."])

I("P1A-31", "PCAP output for UE MAC and RRC", "feature mac rrc as-is S", "P1A-12",
  s="""Write MAC-NR (and optionally RLC/NAS) captures from the UE so Wireshark can decode the traffic.""",
  plan=[
      "Add `ue_pcap_writer` in `lib/ue/stack/` wrapping `ocudu_pcap` (`include/ocudu/pcap/`): MAC PDUs in both directions with RNTI type, RNTI, direction, SFN/slot and HARQ id context; enable/disable and file name from configuration.",
      "Writing happens off the RT path (hand PDUs to a low-priority executor as the DU does).",
      "Hook points: MAC DL after successful decode, MAC UL when the TB is built; BCCH and RAR included.",
      "Test: produce a capture from the @P1A-30 scenario and check with `tshark -r <file> -Y mac-nr` in the test (skip with a clear message if `tshark` is absent) that the frame count matches and no frame is flagged malformed.",
  ],
  reuse=["`include/ocudu/pcap/dlt_pcap.h`, `mac_pcap.h`, `rlc_pcap.h`", "`lib/mac/mac_dl/mac_cell_pcap_writer.*` (DU-side usage)"],
  acc=["`ctest -L ue_mac` passes; a sample capture attached to the PR opens in Wireshark without malformed frames."])
