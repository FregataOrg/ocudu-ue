from .common import I

HO_CTX = """Handover is implemented in the order F1 (intra-CU, inter-DU) -> N2 -> Xn, on the virtual L1, before the PHY exists.
From the UE's point of view the three variants are almost identical (measurement report, RRCReconfiguration with
reconfigurationWithSync, random access to the target, L2 re-establishment, key update); the differences are on the
network side. PHY-level verification over RF is @P3-17."""

HO_REF = ["srsRAN 4G `srsue/src/stack/rrc_nr/` (reconfiguration with sync handling) - AGPL",
          "UERANSIM `src/ue/rrc/` (measurement and cell handling) - AGPL"]

I("P1C-01", "Research: gNB handover support and multi-cell test infrastructure in this tree", "research rrc S 38.300", "P1B-24",
  s="""Establish what the in-tree gNB supports for F1, N2 and Xn handover and what test infrastructure must be added on the network side.""",
  ctx=HO_CTX + """
Known so far: CU-CP mobility routines exist (`lib/cu_cp/routines/mobility/`: intra-CU, inter-CU NG and Xn, conditional
handover) with unit tests (`tests/unittests/cu_cp/cu_cp_inter_du_handover_test.cpp`, `cu_cp_intra_du_handover_test.cpp`,
`cu_cp_inter_cu_ng_handover_test.cpp`, `cu_cp_inter_cu_xn_handover_test.cpp`) that use mocks for DU, CU-UP, AMF and the
peer CU-CP. The multi-DU integration tests in `tests/integrationtests/du_high_cu/cu_multi_du_test.cpp` are commented out.""",
  plan=[
      "For each variant document: trigger (measurement event configuration in `configs/mobility.yml`, `include/ocudu/cu_cp/mobility_manager_config.h`), message flow, which components are exercised by existing tests and which are mocked.",
      "Determine what is needed to run two DU-high instances under one CU-CP in the @P1B-19 fixture (F1 handover), two CU-CPs with one fake AMF supporting NGAP handover preparation/resource allocation (N2), and two CU-CPs with an in-memory XnAP link (Xn; see `mock_xnc_cu_cp.*`, `configs/xnap.yml`).",
      "Check whether the DU supports intra-DU inter-cell handover with several cells per DU (simplest first target) and record it.",
      "State for each variant how user-plane continuity is handled on the network side (data forwarding, path switch) and what the fake UPF must support.",
      "Write `docs/ue/design/handover-test-infra.md` and adjust the bodies of @P1C-02, @P1C-08, @P1C-09 and @P1C-11 if needed.",
  ],
  spec=["TS 38.300 §9.2.3.2 (handover), §9.2.3.2.1 (C-plane handling)", "TS 38.401 §8.2.1.1 (inter-gNB-DU mobility)", "TS 23.502 §4.9.1.2 (Xn based), §4.9.1.3 (N2 based)"],
  acc=["Design note merged; follow-up issue bodies confirmed or amended."])

I("P1C-02", "Virtual L1: multiple cells with synthetic measurements", "feature virtual-l1 new M 38.215", "P1C-01",
  s="""Let one UE see several gNB cells through the virtual L1, each with a scriptable signal level.""",
  ctx=HO_CTX,
  plan=[
      "Extend `virtual_l1_fapi_adaptor` so that several sectors (possibly belonging to different DU instances) are visible to the attached UE; each has a `virtual_cell_radio_state { float ss_rsrp_dbm; float ss_rsrq_db; float ss_sinr_db; bool reachable; }` settable from tests at any slot.",
      "UE side: `start_cell_search` reports reachable cells; `on_rrm_measurement` is generated periodically for the serving cell and configured neighbour frequencies/PCIs from the scripted values (optionally with seeded noise).",
      "Serving-cell switch: the UE-side endpoint follows the cell selected by `configure_cell` with a target PCI (multi-cell handle decided in @P1A-01); DL from other cells is not delivered; UL goes to the selected cell only.",
      "`on_sync_status` derives from the serving cell's scripted SINR against thresholds.",
      "Tests: two cells, measurements follow the script; switching the serving cell re-routes PRACH to the target sector.",
  ],
  spec=["TS 38.215 §5.1.1, §5.1.3, §5.1.5 (SS-RSRP, SS-RSRQ, SS-SINR definitions)"],
  acc=["`ctest -L ue_vl1` passes under `ue-asan`."])

I("P1C-03", "UE RRC: measurement configuration and reporting", "feature rrc new L 38.331", "P1C-02",
  s="""Implement measConfig handling, event evaluation and MeasurementReport.""",
  ctx=HO_CTX,
  plan=[
      "VarMeasConfig: measObject (NR SSB-based), reportConfig (event-triggered A1, A2, A3, A5 and periodical), measId, quantityConfig (layer-3 filtering with filter coefficient), s-Measure; add/modify/remove lists.",
      "Layer-3 filtering of measurements from `on_rrm_measurement`; event entry/leave conditions with hysteresis, offsets and time-to-trigger using virtual time; VarMeasReportList, reportAmount and reportInterval.",
      "Build `MeasurementReport` (serving cell results, neighbour cell list sorted by the trigger quantity, limited by maxReportCells) and send on SRB1.",
      "Measurement gaps: not needed for intra-frequency; reject/ignore inter-frequency objects with a log entry.",
      "Tests: A3 with time-to-trigger fires only after the condition held long enough; leaving condition stops reports; periodical reporting count; removal of a measId stops its reports. Decode produced reports with the in-tree network-side handling (`tests/unittests/rrc/rrc_ue_meas_report_test.cpp` shows the expected content).",
  ],
  reuse=["`lib/rrc/ue/rrc_measurement_types_asn1_converters.*` (network-side conversion of the same IEs)", "`lib/cu_cp/cell_meas_manager/` (builds the measConfig the UE must parse)", "`include/ocudu/ran/meas_types.h`"],
  spec=["TS 38.331 §5.5.1 to §5.5.5 (measurement configuration, performing measurements, report triggering, reporting), §6.3.2 (MeasConfig IEs)", "TS 38.133 §9.2 (intra-frequency measurement requirements, as background)"],
  ref=HO_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1C-04", "UE RRC: reconfiguration with sync (handover execution)", "feature rrc mac rlc pdcp new L 38.331", "P1C-03",
  s="""Execute a handover command: synchronise to the target cell and re-establish L2 as instructed.""",
  ctx=HO_CTX,
  plan=[
      "On RRCReconfiguration containing `spCellConfig.reconfigurationWithSync`: start T304; stop T310; MAC reset; apply `spCellConfigCommon` of the target and the new C-RNTI (`newUE-Identity`); instruct L1 to switch to the target PCI/frequency; trigger random access on the target (contention-free if `rach-ConfigDedicated` is present, see @P1C-05).",
      "Per-bearer actions as signalled: `reestablishRLC`, `reestablishPDCP`, `recoverPDCP`; PDCP re-establishment for AM DRBs retransmits unacknowledged SDUs and PDCP status report is sent if `statusReportRequired` (use the `reestablish`, `data_recovery` and status-report functions of the in-tree PDCP).",
      "Security: if `masterKeyUpdate` is present derive the new K_gNB (@P1C-06) and reconfigure all PDCP entities.",
      "On successful random access completion: stop T304, send `RRCReconfigurationComplete` on the target cell.",
      "Tests with `fake_ue_l1`: handover command leads to PRACH on the target, completion message, new C-RNTI in use; an AM DRB with unacknowledged data delivers every SDU exactly once across the handover (against the loopback peer with a scripted re-establishment).",
  ],
  reuse=["`lib/cu_cp/routines/mobility/handover_reconfiguration_routine.*`, `lib/rrc/ue/procedures/rrc_reconfiguration_procedure.*` (network side)", "`include/ocudu/pdcp/pdcp_tx.h`, `pdcp_rx.h` (`reestablish`, `data_recovery`)"],
  spec=["TS 38.331 §5.3.5.5.2 (reconfiguration with sync), §5.3.5.6 (radio bearer configuration), §5.3.5.8.3 (T304 expiry)", "TS 38.323 §5.1.2 (PDCP re-establishment), §5.5 (data recovery), §5.4.1 (status report)", "TS 38.322 §5.1.2 (RLC re-establishment)", "TS 38.321 §5.12 (MAC reset)"],
  ref=HO_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1C-05", "UE MAC: contention-free random access for handover", "feature mac new M 38.321 38.213", "P1C-04",
  s="""Support random access with dedicated preambles and the handover completion rules.""",
  ctx=HO_CTX,
  plan=[
      "Extend `ue_mac_ra_procedure`: `rach-ConfigDedicated` (CFRA resources per SSB with dedicated preamble index, occasions mask); select CFRA when the associated SSB is above `rsrp-ThresholdSSB`, otherwise fall back to contention-based.",
      "CFRA completion: RAR with the matching RAPID completes the procedure (no contention resolution); the first PUSCH carries the C-RNTI CE as required and the RRCReconfigurationComplete.",
      "CBRA in connected mode (C-RNTI MAC CE in Msg3; contention resolved by PDCCH addressed to the C-RNTI with a UL grant for new transmission).",
      "Discard dedicated resources after completion; power ramping and backoff as for CBRA.",
      "Tests: CFRA success; CFRA fallback to CBRA when RSRP is below the threshold; connected-mode CBRA resolved by C-RNTI grant; RAR window expiry retries with the dedicated preamble.",
  ],
  spec=["TS 38.321 §5.1.1, §5.1.2, §5.1.4 (CFRA completes on RAR reception), §5.1.5, §5.1.6 (completion of the random access procedure)", "TS 38.213 §8.1, §8.2", "TS 38.331 §6.3.2 (RACH-ConfigDedicated)"],
  ref=["srsRAN 4G `srsue/src/stack/mac_nr/proc_ra_nr.cc` - AGPL"],
  acc=["`ctest -L ue_mac` passes under `ue-asan`."])

I("P1C-06", "AS key update on handover (K_NG-RAN*, NCC, NH)", "feature security rrc new M 33.501", "P1C-04",
  s="""Derive the new access-stratum keys during handover and re-establishment.""",
  ctx=HO_CTX,
  plan=[
      "Maintain {K_gNB, NH, NCC} in the UE AS security context. On `masterKeyUpdate` with `nextHopChainingCount`: if the signalled NCC equals the stored one use horizontal derivation (K_NG-RAN* from the current K_gNB); otherwise iterate NH (`derive_nh`, @P1B-06) until NCC matches and use vertical derivation. Inputs: target PCI and target SSB ARFCN (`generate_k_ng_ran_star` in `include/ocudu/security/security.h`).",
      "`keySetChangeIndicator` true: K_gNB is re-derived from the current K_AMF (intra-cell key change after NAS re-keying); obtain it from NAS.",
      "Derive K_RRCint/K_RRCenc/K_UPint/K_UPenc for the (possibly changed) algorithms in `securityAlgorithmConfig` and apply to all PDCP entities at the correct point of the procedure.",
      "Share the logic with re-establishment (@P1A-25).",
      "Tests: horizontal and vertical derivation cross-checked against the network-side functions used by the CU-CP (`tests/unittests/security/k_gnb_star_gen_helper.cpp`); NCC wrap (3-bit counter).",
  ],
  reuse=["`include/ocudu/security/security.h` (`generate_k_ng_ran_star`, `generate_k_rrc`, `generate_k_up`)"],
  spec=["TS 33.501 §6.9.2.3 (key derivations during handover), §6.9.4 (key-change-on-the-fly), Annex A.10, A.11", "TS 38.331 §5.3.5.7 (AS security key update)"],
  ref=HO_REF,
  acc=["`ctest -L ue_sec` and `ctest -L ue_rrc` pass under `ue-asan`."])

I("P1C-07", "Handover failure: T304 expiry and re-establishment", "feature rrc new S 38.331", "P1C-04",
  s="""Recover when the target cell cannot be accessed.""",
  ctx=HO_CTX,
  plan=[
      "T304 expiry: release dedicated preambles, revert to the configuration used in the source cell (except physical layer), store handover failure information for VarRLF-Report (optional), initiate RRC re-establishment (@P1A-25).",
      "Cell selection for re-establishment may pick the source or the target cell; both must work with the virtual L1 script.",
      "Tests with virtual time: target unreachable -> T304 expiry -> re-establishment on the source cell succeeds and DRB data continues; re-establishment rejected (RRCSetup fallback) leads to a new connection.",
  ],
  spec=["TS 38.331 §5.3.5.8.3 (T304 expiry), §5.3.7 (re-establishment)"],
  ref=HO_REF,
  acc=["`ctest -L ue_rrc` passes under `ue-asan`."])

I("P1C-08", "E2E: F1 handover (intra-CU, inter-DU) over virtual L1", "test rrc mac virtual-l1 L 38.401", "P1C-05 P1C-06",
  s="""First handover end-to-end: one CU-CP, two DUs, UE moves between them with user data running.""",
  ctx=HO_CTX,
  plan=[
      "Extend the @P1B-19 fixture per `docs/ue/design/handover-test-infra.md` (@P1C-01): two DU-high instances, each with a virtual L1 sector, one CU-CP with mobility configuration enabling measurement-triggered handover (A3), one CU-UP, fake AMF and fake UPF. If the research found that multi-cell single-DU is the only workable first step, implement that as test 1 and inter-DU as test 2.",
      "Scenario: UE registered with an active PDU session and a ping stream every 10 ms; script RSRP so the neighbour becomes better; expect MeasurementReport, handover command, RA on the target, RRCReconfigurationComplete; pings continue.",
      "Assertions: UE serving PCI changed; C-RNTI changed; no ping lost (AM DRB, PDCP re-establishment) or at most the number justified in the test comment if the network side does not forward data; handover interruption in slots is reported.",
      "Ping-pong variant: move back to the first cell.",
      "Label `ue_e2e_vl1`; add to PR CI if the runtime stays within the budget, otherwise nightly.",
  ],
  reuse=["`tests/unittests/cu_cp/cu_cp_inter_du_handover_test.cpp` (message flow reference)", "`tests/integrationtests/du_high_cu/cu_multi_du_test.cpp` (currently disabled multi-DU setup)"],
  spec=["TS 38.401 §8.2.1.1 (inter-gNB-DU mobility)", "TS 38.300 §9.2.3.2"],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan`."])

I("P1C-09", "E2E: N2 handover with fake AMF, and Open5GS nightly variant", "test rrc nas virtual-l1 L 23.502 open5gs", "P1C-08",
  s="""Handover between two gNBs through the core network.""",
  ctx=HO_CTX,
  plan=[
      "Fixture: two CU-CP (+CU-UP, DU-high) instances as two gNBs with different gNB IDs, both connected to the fake AMF; no Xn link so the source chooses N2 handover.",
      "Fake AMF additions (@P1B-17): Handover Required -> Handover Request to the target -> Handover Request Acknowledge -> Handover Command to the source; Uplink/Downlink RAN Status Transfer; Handover Notify; UE Context Release Command to the source. NAS security context is kept; NH/NCC pair provided to the target for vertical key derivation. Fake UPF switches the DL tunnel to the target on Handover Notify.",
      "Scenario and assertions as in @P1C-08, plus: UE applies vertical key derivation (NCC changed) and traffic is ciphered correctly after handover.",
      "Nightly variant in the combined process (@P1B-23) against Open5GS with two gNB instances, if Open5GS supports the N2 handover flow in the pinned version (verify; otherwise document and skip).",
  ],
  reuse=["`tests/unittests/cu_cp/cu_cp_inter_cu_ng_handover_test.cpp`", "`tests/unittests/ngap/ngap_handover_test.cpp`, `ngap_handover_preparation_procedure_test.cpp`", "`lib/cu_cp/routines/mobility/inter_cu_handover_*`"],
  spec=["TS 23.502 §4.9.1.3 (inter NG-RAN node N2 based handover)", "TS 38.413 §8.4 (handover procedures)", "TS 33.501 §6.9.2.3.3"],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan`; nightly variant result recorded."])

I("P1C-10", "5GMM: mobility registration update after tracking area change", "feature nas new M 24.501", "P1C-09",
  s="""Perform a registration update when the UE enters a tracking area outside its TAI list.""",
  ctx=HO_CTX,
  plan=[
      "RRC reports the serving cell's TAC/PLMN to NAS after handover completion and after cell (re)selection (from SIB1 or from the handover command's cell information when available).",
      "5GMM: if the TAI is not in the stored TAI list, start mobility registration update in connected mode: Registration Request (type mobility updating, 5G-GUTI, ngKSI of the current context, PDU session status, uplink data status if needed), integrity protected with the current NAS context; handle Registration Accept (new TAI list, possibly new 5G-GUTI) and send Registration Complete when required.",
      "Periodic registration update on T3512 expiry (same message with type periodic updating).",
      "Abnormal cases per TS 24.501 §5.5.1.3.7 limited to T3510 expiry and retry; reject causes #9 / #10 (re-register as initial) per §5.5.1.3.5 (not accepted by the network).",
      "Tests with the NAS harness: TAI change triggers the update; T3512 expiry triggers periodic update; no update when the TAI is in the list. E2E: extend @P1C-09 so the target cell is in a different TA and assert the update completes via the fake AMF.",
  ],
  spec=["TS 24.501 §5.5.1.3 (registration procedure for mobility and periodic registration update)", "TS 23.502 §4.2.2.2.2"],
  ref=["UERANSIM `src/ue/nas/mm/` - AGPL", "Open5GS `src/amf/` - AGPL"],
  acc=["`ctest -L ue_nas` and `ctest -L ue_e2e_vl1` pass under `ue-asan`."])

I("P1C-11", "E2E: Xn handover between two CU-CPs", "test rrc virtual-l1 L 23.502", "P1C-09",
  s="""Handover between two gNBs over Xn with path switch at the core.""",
  ctx=HO_CTX,
  plan=[
      "Fixture: the two gNBs of @P1C-09 connected by an in-memory XnAP link (replace `mock_xnc_cu_cp` by a real peer CU-CP; see `configs/xnap.yml` and `include/ocudu/xnap/`).",
      "Fake AMF additions: Path Switch Request -> Path Switch Request Acknowledge (new NH/NCC pair); fake UPF switches the DL tunnel and sends an end marker on the old path if the network side expects it.",
      "Scenario and assertions as in @P1C-08; additionally assert horizontal key derivation at the handover and that the NCC stored by the UE matches after the next handover (vertical derivation using the NH from path switch).",
      "Three consecutive handovers A -> B -> A -> B with continuous ping.",
  ],
  reuse=["`tests/unittests/cu_cp/cu_cp_inter_cu_xn_handover_test.cpp`", "`tests/unittests/xnap/xnap_handover_preparation_procedure_test.cpp`", "`tests/unittests/ngap/ngap_path_switch_procedure_test.cpp`"],
  spec=["TS 23.502 §4.9.1.2 (Xn based inter NG-RAN handover)", "TS 38.423 §8.2.1 (handover preparation)", "TS 33.501 §6.9.2.3.2"],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan`; Phase 1c report `docs/ue/reports/phase1c.md` summarises the three variants."])
