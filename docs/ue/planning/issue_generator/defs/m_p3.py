from .common import I

P3_CTX = """Phase 3 is a continuing phase: real RF with USRP, behaviour required on real networks (timing advance, power control,
measurements), test-mode and host interfaces, abnormal-case robustness. Each issue is independently valuable."""

I("P3-01", "USRP bring-up with `ocudu_radio_uhd` over a cabled, attenuated link", "feature rf adapt L 38.101-1", "P2B-15",
  s="""Connect the UE to an OCUDU gNB through two USRPs with coaxial cables and attenuators.""",
  ctx=P3_CTX,
  plan=[
      "`UE_PHY_BACKEND=SPLIT8_UHD`: UE configuration for the UHD driver (device args, clock/time source, sampling rate, TX/RX frequencies from band and ARFCN, gains).",
      "RX gain control: simple AGC keeping the ADC level in range during search and tracking (step size and hysteresis configurable); TX gain mapping from requested power to USRP gain with a calibration offset from configuration.",
      "Handle real-hardware effects absent in ZMQ: overflow/underflow/late events, TX/RX switching for TDD (zeroed samples and timed bursts), DC offset and IQ imbalance left to UHD calibration (document the commands).",
      "Lab setup document `docs/ue/lab/usrp-cabled-setup.md`: wiring diagram with attenuation values (at least 30 dB between TX and RX ports), supported devices (B200/B210, X310/N310), reference clock options (shared 10 MHz/PPS versus free-running), safety note on maximum input power, regulatory note: cabled operation only unless a licence covers the band.",
      "Manual test procedure and expected results: cell found, registration, `ping -I ue0`, 5 minutes stable.",
  ],
  reuse=["`lib/radio/uhd/*`", "`configs/gnb_rf_b200_tdd_n78_20mhz.yml`, `configs/gnb_rf_b210_fdd_srsUE.yml` (gNB-side RF configs)"],
  spec=["TS 38.101-1 §5.2 (operating bands), §5.4.2 (channel raster), §6.2 (transmitter power, for the calibration discussion)"],
  ref=["srsRAN 4G `srsue/src/phy/nr/` and `lib/src/radio/` - AGPL"],
  acc=["Recorded manual run attached to the PR (logs + metrics): stable connection and ping over the cabled link for 5 minutes."])

I("P3-02", "Lab runner: scheduled and manual USRP jobs", "infra ci rf S", "P3-01",
  s="""Automate the cabled USRP scenario on a lab machine.""",
  plan=[
      "Self-hosted runner with label `ue-lab` (same security rules as @P2B-11); inventory file describing attached devices (serials, cabling, attenuation).",
      "Workflow `ue_lab.yml` (`workflow_dispatch` and weekly `schedule`): build `ue-release-lto`, start Open5GS and gNB on the lab host(s), run `oue` with the UHD config, execute the ping/iperf3 script from @P2B-12, upload logs and metrics.",
      "Health checks before the run (devices enumerate, reference lock) and guaranteed teardown so the RF is never left transmitting.",
  ],
  acc=["Manual dispatch succeeds on the lab runner; teardown verified when the job is cancelled."])

I("P3-03", "Timing advance tracking over real RF", "feature phy mac M 38.213 38.133", "P3-01",
  s="""Keep uplink timing aligned continuously: TA commands, timeAlignmentTimer, and DL timing drift compensation.""",
  ctx=P3_CTX,
  plan=[
      "Apply MAC CE TA commands with the correct application time and granularity for the UL SCS; accumulate N_TA; bound checks.",
      "UE autonomous adjustment: follow DL timing changes with the rate limits of TS 38.133 §7.1.2.1 (gradual timing adjustment: maximum autonomous adjustment step and aggregate rate); interaction with the SFO loop (@P2B-04).",
      "`timeAlignmentTimer` expiry handling end-to-end: flush HARQ buffers, release PUCCH/SRS, stop UL except PRACH (MAC part exists from Phase 1; verify with the real PHY).",
      "Tests: ZMQ channel broker with programmable delay ramp (models movement / clock drift): the gNB's measured timing offset stays within the CP while TA commands flow; forced timer expiry triggers RA; cabled RF run with a deliberate initial delay (long cable or broker) recorded.",
  ],
  spec=["TS 38.213 §4.2", "TS 38.133 §7.1 (UE transmit timing), §7.3 (timing advance)", "TS 38.321 §5.2"],
  acc=["`ctest -L ue_phy_split8` (delay-ramp test) passes; lab run recorded."])

I("P3-04", "Uplink power control (PUSCH, PUCCH, PRACH) and power headroom reporting", "feature phy mac new L 38.213 38.321", "P3-01",
  s="""Compute transmit power per channel according to the specification and report power headroom.""",
  ctx=P3_CTX,
  plan=[
      "Pathloss estimation from SS-RSRP (L3-filtered) and `ss-PBCH-BlockPower` (SIB1).",
      "PUSCH: P = min(P_CMAX, P_O + 10log10(2^mu * M_RB) + alpha * PL + Delta_TF + f) with P_O/alpha from configuration (Msg3 uses preambleReceivedTargetPower + msg3-DeltaPreamble and the RAR TPC), closed-loop accumulation of TPC commands from DCI 0_0/0_1 (in-tree tables `include/ocudu/ran/pusch/pusch_tpc.h`).",
      "PUCCH: P_O_PUCCH, deltaF per format, TPC from DCI 1_0/1_1 (`include/ocudu/ran/pucch/pucch_tpc.h`). PRACH: preambleReceivedTargetPower + DELTA_PREAMBLE + power ramping + PL.",
      "P_CMAX from power class 3 and configured p-Max; map dBm to radio gain through the calibration of @P3-01.",
      "PHR in MAC: triggers (`phr-PeriodicTimer`, `phr-ProhibitTimer`, pathloss change `phr-Tx-PowerFactorChange`), Single Entry PHR MAC CE (reuse `include/ocudu/ran/logical_channel/phr_report.h`, `include/ocudu/mac/phr_config.h`); include in the UL mux priority order.",
      "Tests: unit tests of each formula against hand-computed cases; closed loop: the gNB power controller (`lib/scheduler/support/pusch_power_controller.*`) converges the UE to the target SINR in the ZMQ setup with a programmable attenuation; PHR decoded by the gNB matches the UE's computed headroom.",
  ],
  reuse=["`include/ocudu/ran/pusch/pusch_tpc.h`, `pucch/pucch_tpc.h`, `power_control/`", "`include/ocudu/ran/logical_channel/phr_report.h`", "`lib/mac/mac_ul/ul_phr.h` (decoder mirror)"],
  spec=["TS 38.213 §7.1 (PUSCH), §7.2 (PUCCH), §7.4 (PRACH), §7.7 (power headroom)", "TS 38.321 §5.4.6, §6.1.3.8", "TS 38.101-1 §6.2.1 (UE maximum output power), §6.2.4 (configured transmitted power)"],
  ref=["srsRAN 4G `lib/src/phy/phch/` power control helpers and `srsue/src/stack/mac_nr/` PHR handling - AGPL"],
  acc=["Unit and ZMQ closed-loop tests pass; lab run shows stable gNB-side SINR while attenuation is varied."])

I("P3-05", "RRM measurements from the real PHY: SS-RSRP, SS-RSRQ, SS-SINR", "feature phy rrc new M 38.215 38.133", "P3-01",
  s="""Produce measurements of the serving cell and intra-frequency neighbours for RRC.""",
  ctx=P3_CTX,
  plan=[
      "SS-RSRP from SSS (and optionally PBCH DMRS) resource elements, SS-RSRQ = N * RSRP / RSSI with NR carrier RSSI measured in the SSB symbols, SS-SINR; per SSB index; reported in dBm/dB with the receive gain calibration applied.",
      "Neighbour cells on the serving frequency: periodic PSS/SSS search within the SMTC window (`ssb-MTC`), tracking a list of detected PCIs and their timing; interference from the serving cell handled by correlation only (no cancellation).",
      "L1 filtering and reporting period per TS 38.133; deliver via `on_rrm_measurement` to the RRC measurement engine (@P1C-03 if Phase 1c is done; otherwise logged and exposed in metrics).",
      "Radio link monitoring proper: hypothetical PDCCH BLER mapping from SSB SINR to in-sync/out-of-sync (Q_in/Q_out) replacing the Phase 2 approximation.",
      "Tests: ZMQ with two gNB signals summed at programmable levels: reported RSRP difference tracks the configured difference within 1 dB; neighbour detected and reported; out-of-sync when the serving signal is attenuated below the threshold.",
  ],
  spec=["TS 38.215 §5.1.1, §5.1.3, §5.1.5", "TS 38.133 §8.1 (radio link monitoring), §9.2 (intra-frequency measurements)", "TS 38.331 §5.5.3 (performing measurements)"],
  ref=["srsRAN 4G `lib/src/phy/sync/ssb.c` (measurement part), `lib/src/phy/ch_estimation/csi_rs.c` - AGPL"],
  acc=["`ctest -L ue_phy_split8` measurement tests pass; values visible in UE metrics."])

I("P3-06", "RRM measurement accuracy tests against TS 38.533 conditions", "test phy S 38.533 38.133", "P3-05",
  s="""Quantify measurement accuracy under the side conditions used by the conformance specification.""",
  plan=[
      "Select the SS-RSRP/SS-RSRQ/SS-SINR intra-frequency accuracy test cases of TS 38.533 §6.7 (measurement performance requirements) applicable to FR1 SA and extract their conditions (Es/Iot, Io range, cell power settings) and accuracy limits from TS 38.133 §10.1.",
      "Reproduce the conditions with the ZMQ channel broker (absolute accuracy needs RF calibration and is evaluated in the lab only; relative accuracy and the Es/Iot-dependent error are evaluated in simulation).",
      "Report error statistics versus limits in `docs/ue/reports/rrm-accuracy.md`; add a regression gate on the simulated relative accuracy.",
  ],
  spec=["TS 38.533 §6.7.1.1.1, §6.7.1.1.2 (SS-RSRP absolute/relative accuracy), §6.7.2.1 (SS-RSRQ), §6.7.3.1 (SS-SINR)", "TS 38.133 §10.1.2 to §10.1.16 (accuracy requirements)"],
  acc=["Report merged; regression gate in nightly CI."])

I("P3-07", "TS 38.509 test control: test mode activation and UE test loop mode A", "feature test-mode nas pdcp new M 38.509", "P3-01",
  s="""Implement the UE special conformance test functions needed for loopback of DRB data at PDCP level.""",
  ctx=P3_CTX + """
Test loop functions are UE features (activated by test control messages carried in NAS transport), not test-bench code.""",
  plan=[
      "Test control (TC) message codec and handler: ACTIVATE TEST MODE / COMPLETE, DEACTIVATE TEST MODE / COMPLETE, CLOSE UE TEST LOOP / COMPLETE, OPEN UE TEST LOOP / COMPLETE (TS 38.509 §6: protocol discriminator 1111; each message is defined by reference to TS 36.509 §6.x, which must be added to the spec index). Routing: TC messages arrive as NAS-level PDUs in RRC DLInformationTransfer / ULInformationTransfer (TS 38.509 §6.1) with NAS security per TS 24.501 §4.4; dispatch them by protocol discriminator in the NAS message handler to the TC entity (they are not carried inside 5GMM DL NAS TRANSPORT).",
      "Disabled by default: accepted only when `test_mode.enable: true` in the UE configuration (security: test mode must never be reachable on a normally configured UE).",
      "UE test loop mode A: PDCP SDUs received on a DRB are looped back to the UL PDCP of the same DRB, with optional UL PDCP SDU scaling per the LB setup list; bypass the TUN/gateway while the loop is closed.",
      "gNB/test-side driver: a test helper that sends TC messages through the fake AMF and generates DL data on the DRB.",
      "Tests (virtual L1 E2E fixture): activate, close loop mode A, send 100 DL SDUs of mixed size, receive 100 UL SDUs with identical content (or scaled size as configured), open loop, deactivate; TC messages rejected when test mode is disabled in the configuration.",
  ],
  spec=["TS 38.509 §5.2 (activation and deactivation of 5GS test mode), §5.3.2 (close UE test loop), §5.3.3 (open UE test loop), §5.3.4.1 (UE test loop mode A operation), §6.1 (transport of TC messages), §6 (message definitions)", "TS 36.509 §6 (message contents referenced by TS 38.509)", "TS 38.508-1 §4.7A (default TC message contents)"],
  acc=["`ctest -L ue_e2e_vl1` test-loop tests pass under `ue-asan`."])

I("P3-08", "TS 38.509 UE test loop mode B", "feature test-mode sdap new S 38.509", "P3-07",
  s="""Add loopback above SDAP with the IP PDU delay timer.""",
  plan=[
      "Mode B: PDCP SDUs / SDAP SDUs received on any DRB are returned in the UL on the QoS flow/DRB determined by the UL mapping (TFT / QoS rules), after the delay given by the IP PDU delay timer (T_delay_modeB) when non-zero; buffering limits as specified.",
      "Behaviour on RRC release while the loop is closed and data is buffered (transmission after connection re-establishment as specified).",
      "Tests: loop with zero delay and with a 1 s delay in virtual time; multiple SDUs keep order.",
  ],
  spec=["TS 38.509 §5.3.4.2.1 (general), §5.3.4.2.3 (UE test loop mode B operation for standalone NR)"],
  acc=["`ctest -L ue_e2e_vl1` passes under `ue-asan`."])

I("P3-09", "Design: conformance-like scenario framework with the OCUDU gNB as system-simulator substitute", "docs test rrc nas M 38.523-1 38.508-1", "P3-01", design=True,
  s="""Decide how protocol conformance scenarios are expressed and executed without a commercial system simulator.""",
  ctx=P3_CTX + """
TS 38.523-1 test cases assume a system simulator that can send arbitrary, including erroneous, signalling. The OCUDU gNB
is a real network implementation and cannot do that out of the box.""",
  plan=[
      "Select the first batch of test purposes from TS 38.523-1 (suggested: idle mode cell selection, RRC connection establishment/release/reject, security mode failure cases, RRC reconfiguration, RLF and re-establishment, registration accept/reject causes, authentication failure cases, PDU session establishment/reject) using TS 38.523-2 applicability for an FR1 SA UE with the implemented feature set.",
      "Choose the execution vehicle per layer: (a) scripted-network unit level (`fake_ue_l1` + scripted RRC/NAS messages; full control, used already), (b) E2E with fake AMF fault injection (NAS cases), (c) gNB-side hooks for RRC fault injection (which hooks are needed in CU-CP tests doubles, without changing production gNB code).",
      "Define the scenario description format (C++ test with a small DSL, or data-driven YAML) and the mapping table test-case-ID -> test name -> status, stored in `docs/ue/conformance/matrix.md` and tagged in tests with `OCUDU_TEST_REQUIREMENTS(\"TS38.523-1-<id>\")`.",
      "Note on TTCN-3 (TS 38.523-3): record whether using the ETSI TTCN-3 suite with an adapter is in scope later (tooling and licence constraints); not planned now.",
      "Default message contents follow TS 38.508-1 §4.6 / §4.7.",
  ],
  spec=["TS 38.523-1 §6 to §10", "TS 38.523-2 Release 19 (applicability; the Rel-18 version is a pointer to Rel-19)", "TS 38.508-2 Release 19 (common ICS; Rel-18 is a pointer version)", "TS 38.508-1 §4.5 to §4.7"],
  acc=["Design note and initial matrix merged; follow-up implementation issues created per batch."])

I("P3-10", "AT command interface (TS 27.007 subset)", "feature os-if new M 27.007", "P1B-16",
  s="""Expose modem control through AT commands on a pseudo-terminal or TCP socket.""",
  ctx=P3_CTX,
  plan=[
      "`ue_at_server` (`lib/ue/at/`): line-based parser (command, parameters, `=?` test, `?` read, `=` set), response formatter (`OK`, `ERROR`, `+CME ERROR: <n>`), unsolicited result code dispatcher; transports: PTY (path printed at start) and optional localhost TCP.",
      "Commands: `AT`, `ATI`, `+CGMI/+CGMM/+CGMR/+CGSN`, `+CIMI`, `+CFUN` (0/1/4), `+COPS` (read, automatic), `+C5GREG` (n = 0..2 with URCs), `+CGDCONT` (define context: DNN, PDP type IP), `+CGACT`, `+CGPADDR`, `+CGCONTRDP`, `+CESQ` (NR fields from measurements), `+CEER`, `+CMEE`.",
      "Mapping to the stack through a narrow `ue_control_interface` (power on/off, register/deregister, activate/deactivate PDU session, state queries) so MBIM (@P3-11) can share it.",
      "Tests: parser unit tests (quoting, concatenated commands, errors); control mapping against a fake control interface; E2E on virtual L1: `AT+CFUN=1` leads to registration and `+C5GREG: 1` URC, `AT+CGACT=1,1` establishes the session, `AT+CGPADDR` returns the address.",
  ],
  spec=["TS 27.007 §4 (syntax and procedures), §5 (general commands: +CGMI, +CGMM, +CGMR, +CGSN, +CIMI)", "TS 27.007 §7.3 (+COPS), §8.2 (+CFUN), §8.69 (+CESQ), §9.1 (+CMEE), §9.2 (+CME ERROR result code)", "TS 27.007 §10.1.1 (+CGDCONT), §10.1.10 (+CGACT), §10.1.14 (+CGPADDR), §10.1.23 (+CGCONTRDP), §10.1.47 (+C5GREG)"],
  ref=["ModemManager / libqmi / libmbim documentation for host expectations - (LGPL/GPL; read-only)"],
  acc=["`ctest -L ue_app` passes under `ue-asan`; clause numbers in code comments verified against the pinned TS 27.007 version."])

I("P3-11", "Design: MBIM host interface including 5G extensions", "docs os-if S mbim", "P3-10", design=True,
  s="""Decide whether and how to expose an MBIM control interface for OS integration.""",
  ctx="""The spec index contains MBIM v1.0 (2012), which predates 5G SA; 5G needs the Microsoft MBIM extensions (MBIMEx 2.0/3.0+).
QMI has no public specification. Android uses the Radio HAL (AIDL).""",
  plan=[
      "Compare options for host integration of a software UE on Linux: AT over PTY with ModemManager's generic plugin; MBIM over a CUSE/virtual `cdc-wdm` style device or a ModemManager-compatible proxy; staying with the TUN interface plus a small control CLI. Record effort, value and licence constraints.",
      "If MBIM is chosen: list the CIDs required for 5G SA data (device caps, subscriber ready, radio state, register state incl. MBIMEx registration params, packet service, provisioned contexts, connect, IP configuration, signal state) and the MBIMEx version needed; define the transport and the test approach (`mbimcli` from libmbim as the peer in tests).",
      "Deliver `docs/ue/design/host-interface.md` with a recommendation; create implementation issues only after the maintainer decides.",
  ],
  spec=["USB-IF MBIM v1.0 Errata-1 §9 (MBIM control messages), §10 (MBIM-specific command mechanism; CIDs in §10.5: DEVICE_CAPS 10.5.1, SUBSCRIBER_READY_STATUS 10.5.2, RADIO_STATE 10.5.3, REGISTER_STATE 10.5.9, PACKET_SERVICE 10.5.10, SIGNAL_STATE 10.5.11, CONNECT 10.5.12, PROVISIONED_CONTEXTS 10.5.13, IP_CONFIGURATION 10.5.20)", "Microsoft MBIM extensions documentation (MBIMEx 2.0/3.0/4.0)", "TS 27.007 (for the AT alternative)"],
  acc=["Design note merged with a decision by the maintainer."])

I("P3-12", "RLF recovery and re-establishment robustness with the real PHY", "test rrc phy M 38.331 38.133", "P3-01",
  s="""Verify link failure detection and recovery end-to-end with physical-layer indications.""",
  ctx=P3_CTX,
  plan=[
      "ZMQ channel broker scenarios: short fade (shorter than N310 * indication period + T310) -> no RLF; long fade -> RLF, re-establishment on the same cell when the signal returns before T311; signal never returns -> IDLE, then new registration/service when it returns.",
      "Check counters and timers against SIB1 `ue-TimersAndConstants`; verify data continuity on the AM DRB after re-establishment (PDCP re-establishment and retransmission).",
      "RLC maximum retransmission and RA problem triggers exercised by asymmetric impairments (UL-only blockage).",
      "Lab variant with a programmable attenuator or manual cable disconnection, procedure documented.",
      "Fix defects found in RRC (@P1A-25) and the PHY sync state machine (@P2B-05, @P3-05).",
  ],
  spec=["TS 38.331 §5.3.10, §5.3.7, §5.3.11 (UE actions upon going to RRC_IDLE)", "TS 38.133 §8.1"],
  acc=["Nightly ZMQ scenarios pass; lab procedure recorded once."])

I("P3-13", "NAS back-off and retry suppression per GSMA TS.34", "feature nas new M 24.501 gsma-ts.34", "P1B-10",
  s="""Make sure the UE never produces signalling storms: implement and test the retry limits expected from well-behaved devices.""",
  ctx=P3_CTX + """
GSMA TS.34 (IoT Device Connection Efficiency Guidelines) collects behaviours a device must avoid. The planning document
called 5GMM cause #7 'GPRS services not allowed'; in TS 24.501 it is '5GS services not allowed'.""",
  plan=[
      "Extract from TS.34 sections 5, 7, 8 and 9 the requirements applicable to a 5G SA data device into `docs/ue/conformance/ts34-matrix.md` (requirement id, summary, implemented by, test).",
      "Implement what is missing in 5GMM/5GSM: persistent handling of 'illegal UE/ME', '5GS services not allowed' (#7) and 'N1 mode not allowed' (#27) across power cycles as specified (USIM considered invalid until switch-off or UICC removal; N1 mode disable handling); T3346 congestion back-off (#22) including the stored timer; T3396 / back-off for 5GSM causes #26, #27, #67, #69 per DNN/S-NSSAI; exponential back-off for repeated registration failures beyond the specification's counters where TS.34 asks for application-level restraint (expose as a configurable policy for the connection manager, default conservative).",
      "Connection manager policy for automatic re-attempts (PDU session re-establishment after release, re-registration after detach): bounded retries with increasing intervals and jitter.",
      "Tests with virtual time and the fake AMF fault scripts (@P1B-17): for each matrix row a test asserting the number of signalling attempts over a simulated 24 h stays within the limit.",
  ],
  spec=["GSMA TS.34 §5.2 (network efficiency requirements), §5.11 (requirements for communication modules that support 5G), §7 (policy-based connection efficiency; §7.3 back-off example), §8 (radio policy manager: §8.2.2 mobility management, §8.2.3 session management, §8.2.4 timers and counters), §9.1 (rejection with back-off timer), Annex H (alternative local back-off timers)", "TS 24.501 §5.3.9 (congestion control), §5.5.1.2.5, §5.5.1.2.7, §6.2.7, §6.2.8, §6.4.1.4"],
  ref=["UERANSIM `src/ue/nas/mm/` (timer and reject handling) - AGPL"],
  acc=["`ctest -L ue_nas` passes under `ue-asan`; matrix merged with every applicable row covered or explicitly waived by the maintainer."])

I("P3-14", "Field-like scenarios from GSMA TS.11 Annex M", "test nas rrc S gsma-ts.11", "P3-12 P3-13",
  s="""Turn the applicable 5G SA lab scenarios of GSMA TS.11 into automated or documented tests.""",
  plan=[
      "List the TS.11 Annex M scenarios applicable to a data-only FR1 SA UE (Annex M also covers NSA; use the 5G SA applicability column of the Annex G worksheet): 100.2.1 5GC registration, 100.2.2 deregistration, 100.2.3 / 100.2.4 reject causes #27 / #7, 100.6.2 / 100.6.3 security (algorithm advertisement, SUCI), 101.2 PDU session establishment/release, 101.7.1.1 ping, 101.7.4 eMBB data performance, 102.2 registration area update and 102.4 SA mobility if Phase 1c is done; exclude voice/IMS/SMS, CA, slicing and RedCap and note it. Annex M has no coverage-loss case; take it from TS.11 Annex E §60 (operation in areas of poor signal, not stored yet) or define a project scenario.",
      "For each: automated variant on virtual L1 or ZMQ where possible, otherwise a documented manual lab procedure; record in `docs/ue/conformance/ts11-matrix.md`.",
      "Implement the automated ones as E2E tests reusing existing fixtures; no new product code expected (defects found are filed separately).",
  ],
  spec=["GSMA TS.11 v55 Annex M (detailed test procedures for 5G NR UE: §100 attach/detach, §101 PS data, §102 mobility)", "GSMA TS.11 Annex G (test scenario classification and proforma worksheet)"],
  acc=["Matrix merged; automated scenarios run in nightly CI."])

I("P3-15", "SUCI concealment with ECIES Profile A and Profile B", "feature usim security new M 33.501", "P1B-07",
  s="""Protect the SUPI with the standard public-key schemes.""",
  plan=[
      "Profile A: X25519 key agreement; Profile B: secp256r1 (compressed point); both with ANSI-X9.63-KDF (SHA-256), AES-128-CTR encryption of the MSIN and HMAC-SHA-256 MAC tag truncated to 64 bits, as specified in TS 33.501 Annex C.3.",
      "Crypto primitives from the TLS library already linked by `lib/security` (mbedTLS: ECDH on Curve25519 and secp256r1, SHA-256, AES-CTR, HMAC); do not add a dependency. If a primitive is unavailable in the minimum supported mbedTLS version, document it and gate the profile at build time.",
      "Home network public key and key identifier from the USIM configuration; ephemeral key generation from the system CSPRNG, injectable for tests.",
      "Tests: the test data of TS 33.501 Annex C.4 (Profile A and Profile B: given ephemeral private key and home network public key, expected scheme output); end-to-end against Open5GS configured with the corresponding home network key in the nightly job.",
  ],
  spec=["TS 33.501 §6.12.2, Annex C.3 (ECIES), Annex C.4 (test data)", "TS 23.003 §2.2B", "SECG SEC 1 (ECIES primitives)"],
  ref=["UERANSIM SUCI/ECIES code under `src/ue/nas/` and `src/lib/crypt/` - AGPL", "Open5GS `lib/crypt/` and UDM SUCI de-concealment - AGPL", "free5GC `util/suci` - Apache-2.0"],
  acc=["`ctest -L ue_sec` passes with the Annex C.4 vectors; nightly Open5GS registration with Profile A succeeds."])

I("P3-16", "Long-run stress under ThreadSanitizer and memory growth check", "test ci S", "P3-01",
  s="""Detect data races and leaks under sustained mixed traffic.""",
  plan=[
      "Scenario on the ZMQ setup (no USRP needed): 30 minutes of bidirectional iperf3 traffic with periodic RRC release/re-connection (service request or re-registration), handover if available, and injected short fades.",
      "Run 1: `ue-tsan` build (reduced bandwidth to keep real time) - zero TSan reports. Run 2: `ue-release-lto` build with resident-memory sampling every 10 s - slope not significantly above zero after warm-up (linear fit, threshold recorded), no growth of internal pool usage metrics.",
      "Nightly/weekly job on the self-hosted runner; artifacts: TSan log, memory CSV and plot.",
  ],
  acc=["Both runs pass once before closing; job scheduled weekly."])

I("P3-17", "PHY-level handover verification over ZMQ and RF", "test phy rrc M 38.133 38.331", "P3-05 P1C-11",
  s="""Validate handover with the real PHY: neighbour measurement, synchronisation to the target and interruption time.""",
  ctx="""Depends on Phase 1c (handover at L2/L3 on the virtual L1) and on real RRM measurements.""",
  plan=[
      "ZMQ setup with two gNB cells summed through the channel broker with programmable levels (crossing ramps); for inter-DU / N2 / Xn use the network configurations from @P1C-08, @P1C-09, @P1C-11.",
      "UE PHY additions: on reconfigurationWithSync retune/resynchronise to the target using the known PCI and the timing from prior neighbour measurements (no full blind search), switch tracking loops, apply the target's RACH configuration.",
      "Measure handover interruption time (last UL/DL data on source to first on target) and compare with TS 38.133 §6.1.1 as a reference; report in `docs/ue/reports/handover-phy.md`.",
      "Tests: A3-triggered handover with continuous ping (loss bounded and reported); ping-pong; handover failure when the target is switched off mid-procedure -> re-establishment.",
      "Lab variant with two USRP-based gNBs and a combiner, documented.",
  ],
  spec=["TS 38.133 §6.1.1 (NR handover: interruption time, delay requirements)", "TS 38.331 §5.3.5.5.2", "TS 38.213 §8 (random access on the target cell)"],
  acc=["Nightly ZMQ handover test passes; report merged."])
