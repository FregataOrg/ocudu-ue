# Phase 0 exit review

The reverse-loopback correctness criteria passed on `main` at `e271fad9eb` on 2026-12-07. That commit remains the
baseline for the recorded CI timings and gcovr coverage. The fastest measured CTest run took 4.88 s under non-sanitizer
`ue-gcov`, above the 3 s wall-time target.

The exit review ([#35]) merged in [#197] at `b606efdeec`. The stress executable and CMake wiring ([#33]) merged in
[#198] at `3aecef9cf6`. [#199] enabled the nightly `stress-loopback` job, and [UE nightly run 47847093207] passed it
under ASan/UBSan and TSan. The maintainer decides when to close Phase 0.

## Test results

The local measurements used `ocudu-ue-dev:local` on Ubuntu 24.04 with 16 vCPUs and ran
`ctest -L '^(ue_loopback|ue_pdcp|ue_rlc)$' -j 8` from each preset's build directory. CI ran the full `-L '^ue$'`
selection on `ubuntu-24.04` with parallelism set by `nproc`. Both environments used MbedTLS 2.28.8 with IPsec-MB
disabled. The three area labels account for 146 tests per run. CI also ran 13 `ue_support` tests and one `ue_app` test.

| Run                | Preset    | Compiler |  Passed | Wall time (s) | `ue_loopback` (132) | `ue_pdcp` (7) | `ue_rlc` (7) |
| ------------------ | --------- | -------- | ------: | ------------: | ------------------: | ------------: | -----------: |
| Local              | `ue-asan` | GCC 13   | 146/146 |          9.69 |               48.39 |          1.90 |         2.29 |
| Local              | `ue-asan` | Clang 18 | 146/146 |          6.55 |               30.20 |          1.23 |         1.29 |
| Local              | `ue-tsan` | Clang 18 | 146/146 |          9.60 |               51.61 |          2.05 |         2.18 |
| UE tests (gcc)     | `ue-asan` | GCC 13   | 160/160 |         14.55 |               45.72 |          1.52 |         1.88 |
| UE tests (clang)   | `ue-asan` | Clang 18 | 160/160 |         16.89 |               52.05 |          2.02 |         1.93 |
| Nightly `tsan`     | `ue-tsan` | GCC 13   | 160/160 |         57.31 |              187.44 |          7.62 |         8.28 |
| Nightly `coverage` | `ue-gcov` | GCC 13   | 160/160 |          4.88 |               14.36 |          0.57 |         0.64 |

The three area columns use CTest's `s*proc`, the sum of elapsed test-process durations for that label. The local rows
are the supplied baseline measurements. The CI rows are from the [UE pull request run 47758036677] and [UE nightly run
47758451533]. Nightly gcovr reported **95.7% lines (111/116)**, **92.9% functions (13/14)** and **60.3% branches
(47/78)** across UE-owned source paths only (`lib/(ue|nas)`, `include/ocudu/(ue|nas)` and `apps/ue`, per the gcovr
filter in the [nightly coverage configuration]; shared `lib/pdcp`, `lib/rlc` and `lib/security` are excluded from this
percentage).

### The 3 s wall-time target

Local CTest took 6.55–9.69 s at `-j 8`. The full CI selection took 14.55–16.89 s under ASan/UBSan and 57.31 s under
TSan. `ue_add_gtest` registers each discovered GoogleTest case separately, so CTest launches 146 separate test processes
for the three labels. The 132 loopback cases are 61 matrix, 24 RLC segmentation, 16 tamper, seven link-pump, seven
security, six RLC AM, six PDCP timer, three wiring and two RRC cases. Each new process pays for sanitizer and executable
startup, estimated at about 0.25–0.35 s per process in the local measurements. The separate processes turn even short
cases into several waves of startup at the selected parallelism. [UE test registration] · [Loopback test targets]

Running all 61 matrix cases in one process took 3.42 s under local Clang ASan, about 56 ms per case including fixture
work. The non-sanitizer `ue-gcov` run completed all 160 CTest cases in 4.88 s. The loopback advances protocol timers in
virtual millisecond ticks, and the one-process result shows the per-case work is on the millisecond scale. These timings
include setup and do not isolate protocol execution time. [Matrix test] · [Deterministic fixture]

Phase 1 can keep PR feedback fast by bounding the number of separately launched cases or grouping larger parameterized
suites into a single CTest entry if startup begins to dominate. The wrapper already uses `DISCOVERY_MODE PRE_TEST`.
Moving discovery to build time would move case enumeration, while grouping changes the number of test processes.
Recommendation: either re-baseline the 3 s target to match per-case CTest sanitizer startup (~10 s locally / ~17 s in
CI) or group the 61-case matrix into one CTest entry in a follow-up issue. [Top-level GoogleTest wrapper]

## Exit criteria

| Criterion                                                  | Result           | Evidence                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                           |
| ---------------------------------------------------------- | ---------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| (a) PDCP and security in both directions                   | Pass             | [#26] exercised protected SRB1 and DRB with AES, including DRBs with integrity enabled and disabled. [#31] checked 61 bearer configurations across the algorithm pairs below. The UE factory sets TX to uplink and RX to downlink. [UE PDCP direction config] · [Security tests] · [Matrix test]                                                                                                                                                                                                                                                   |
| (a) Direction mismatch, tampering and stale COUNT          | Pass             | [#26] flipped the UE directions and observed SRB1 integrity failures and corrupted plaintext on integrity-disabled DRBs in both directions. [#30] covered header, payload and MAC-I tampering on protected SRB1 and DRB, corrupted delivery with DRB integrity disabled, and silent discard of an otherwise valid stale-COUNT PDU. Valid follow-up traffic was delivered. [Security tests] · [Tamper tests]                                                                                                                                        |
| (b) RLC AM segmentation, reassembly and ARQ under loss     | Pass             | [#25] drove grants and drop injection in both directions. [#28] swept grants and verified reassembly with 12- and 18-bit RLC SNs. A STATUS NACK after `t-Reassembly` caused retransmission of only the missing segment before `t-PollRetransmit` expired. [#27] covered poll-driven recovery, lost STATUS, ordered delivery and the max-retransmission callback. [#31] recovered all numbered SDUs under seeded bidirectional loss. [Link-pump tests] · [RLC grant sweep] · [AM segment-loss test] · [AM recovery tests] · [Matrix test]           |
| (c) RLC UM segmentation, reassembly and discard under loss | Pass             | [#25], [#28] and [#31] covered reassembly and delivery of surviving traffic without retransmission. In [#28], for 6- and 12-bit RLC SNs in both directions, RLC RX `num_lost_pdus` stayed at 0 through the tick before `t-Reassembly` expiry and rose to 1 on expiry as RLC abandoned the incomplete SDU. PDCP delivered the later intact SDU only when its own `t-Reordering` expired. [#29] separately verified PDCP discard and reordering. [Link-pump tests] · [RLC grant sweep] · [UM segment-loss test] · [PDCP timer tests] · [Matrix test] |
| (d) RRC ASN.1 UPER round-trip                              | Pass             | [#32] round-tripped `RRCSetupRequest` and `RRCSetup` on CCCH and `RRCReconfiguration` and `UECapabilityInformation` on DCCH. The protected SRB1 test decoded `RRCSetupComplete` and `UECapabilityInformation` uplink and `RRCReconfiguration` downlink with 128-NEA2/128-NIA2, and verified integrity on all three. [RRC round-trip tests]                                                                                                                                                                                                         |
| Nightly long-run loopback stress                           | Pass             | [#198] added the stress executable and [#199] enabled the nightly job. [UE nightly run 47847093207] ran 100,000 SDUs per direction with seed 602452951 under `ue-asan` (54 s) and `ue-tsan` (2 min 28 s): all SDUs verified, about 63,000 PDUs dropped per direction, RSS growth within limits, and no running timers or pending tasks at shutdown. [#33]                                                                                                                                                                                          |

### PDCP algorithm pairs tested in both directions

Each row shows the number of passing [#31] configurations. Each SRB1 case uses RLC AM with a 12-bit PDCP SN. Each tested
DRB1 pair uses all four combinations of RLC AM or UM and 12- or 18-bit PDCP SN. These PDCP SN widths are independent of
the RLC SN widths in the segmentation tests. Each matrix case submits 20 numbered SDUs per direction with seeded 5%
loss. AM must recover all SDUs and UM delivery must account for the observed link drops. [Matrix parameters] · [Matrix
test]

| Ciphering | Integrity |   SRB1 |   DRB1 |
| --------- | --------- | -----: | -----: |
| NEA0      | NIA0      |      1 |      0 |
| NEA0      | 128-NIA1  |      1 |      4 |
| NEA0      | 128-NIA2  |      1 |      4 |
| NEA0      | 128-NIA3  |      1 |      4 |
| 128-NEA1  | 128-NIA1  |      1 |      4 |
| 128-NEA1  | 128-NIA2  |      1 |      4 |
| 128-NEA1  | 128-NIA3  |      1 |      4 |
| 128-NEA2  | 128-NIA1  |      1 |      4 |
| 128-NEA2  | 128-NIA2  |      1 |      4 |
| 128-NEA2  | 128-NIA3  |      1 |      4 |
| 128-NEA3  | 128-NIA1  |      1 |      4 |
| 128-NEA3  | 128-NIA2  |      1 |      4 |
| 128-NEA3  | 128-NIA3  |      1 |      4 |
| **Total** |           | **13** | **48** |

The matrix spans all four ciphering and all four integrity algorithms across the valid pairs. It includes the null/null
SRB1 pair to exercise the algorithm path allowed for unauthenticated emergency signalling under TS 33.501 Annex D.1
(_Null ciphering and integrity protection algorithms_) and TS 38.331 §5.3.1.2 (_AS Security_). The test does not
exercise emergency call setup. The [#26] and [#30] DRB loopbacks supply `NIA2` with `integrity_enabled = false`
(`security::integrity_enabled::off`). The [UE PDCP configuration test] separately exercises `std::nullopt` for the
integrity algorithm. The explicit NIA0 cases with non-null ciphering or on DRBs are excluded. [Matrix parameters]

### Spec interpretation notes

- TS 38.323 §§5.8 (_Ciphering and deciphering_) and 5.9 (_Integrity protection and verification_) use the configured
  transmission direction for the PDCP security operations. In the UE, the transmitter is uplink and the receiver is
  downlink. TS 33.501 Annex D.2.1.1 and D.3.1.1 (both titled _Inputs and outputs_) specify the direction input. The
  stale-COUNT case exercises TS 38.323 §5.2.2.1 (_Actions when a PDCP Data PDU is received from lower layers_) with a
  correctly protected PDU whose COUNT is below `RX_DELIV`.
- TS 38.322 §4.2.1 (_RLC entities_) defines peer roles and segmentation. §5.2.2 (_UM data transfer_) covers UM
  reassembly and disposal of buffered fragments on `t-Reassembly` expiry (§5.2.2.2.4, _Actions when t-Reassembly
  expires_). §5.2.3 (_AM data transfer_) and §5.3 (_ARQ procedures_) cover AM reassembly and retransmission after a
  STATUS NACK. PDCP's independent `t-Reordering` expiry follows TS 38.323 §5.2.2.2 (_Actions when a t-Reordering
  expires_).
- TS 38.331 §6.2.2 (_Message definitions_) defines the tested RRC messages. §8 (_Protocol data unit abstract syntax_)
  specifies unaligned PER, with §8.2 (_Structure of encoded RRC messages_) describing mapping to lower-layer SDUs and
  §8.3 (_Basic production_) describing the encoding. The CCCH test exercises the codec directly. The DCCH test also
  exercises transport across protected SRB1.

## Security scope and build prerequisite

TS 33.501 §5.2.2 (_User data and signalling data confidentiality_) requires UE implementation of NEA0, 128-NEA1 and
128-NEA2. §5.2.3 (_User data and signalling data integrity_) requires NIA0, 128-NIA1 and 128-NIA2. 128-NEA3 and 128-NIA3
are optional. Annex D (_Algorithms for ciphering and integrity protection_) defines these algorithms. With IPsec-MB
disabled, the shared OCUDU engine provides all four NEA algorithms and 128-NIA1/128-NIA2/128-NIA3, plus a zero-MAC NIA0
path with a receive-side caveat noted below.

| Algorithm | UE support requirement | Shared engine and backend without IPsec-MB                                                                                                                                                                                                                                                                              |
| --------- | ---------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| NEA0      | Mandatory              | Null ciphering bypasses the cipher engine. [Cipher engine selection]                                                                                                                                                                                                                                                    |
| 128-NEA1  | Mandatory              | `ciphering_engine_nea1` calls `security_nea1` for in-tree SNOW 3G. [NEA1 engine] · [SNOW 3G cipher helper]                                                                                                                                                                                                              |
| 128-NEA2  | Mandatory              | `ciphering_engine_nea2` uses MbedTLS AES-CTR on 2.28.8. [NEA2 engine]                                                                                                                                                                                                                                                   |
| 128-NEA3  | Optional               | `ciphering_engine_nea3` calls `security_nea3` for in-tree ZUC. [NEA3 engine] · [ZUC cipher helper]                                                                                                                                                                                                                      |
| NIA0      | Mandatory              | `integrity_engine_generic` appends a zero MAC-I and compares the received MAC-I against zero on RX. Per TS 33.501 Annex D.1, an NIA0 receiver should not check the MAC; the loopback null/null case passes only because both peers emit zero (shared-library limitation, outside MVP scope). [Generic integrity engine] |
| 128-NIA1  | Mandatory              | `integrity_engine_generic` calls `security_nia1` for in-tree SNOW 3G. [Generic integrity engine] · [SNOW 3G integrity helper]                                                                                                                                                                                           |
| 128-NIA2  | Mandatory              | `integrity_engine_nia2_cmac` uses MbedTLS AES-CMAC. On the non-PSA path without `MBEDTLS_CMAC_C`, `integrity_engine_nia2_non_cmac` computes CMAC using MbedTLS AES. [Integrity engine selection] · [NIA2 CMAC engine] · [NIA2 AES fallback]                                                                             |
| 128-NIA3  | Optional               | `integrity_engine_generic` calls `security_nia3` for in-tree ZUC. [Generic integrity engine] · [ZUC integrity helper]                                                                                                                                                                                                   |

`integrity_engine_generic` handles NIA0, NIA1 and NIA3 in normal engine selection. The selector also supports MbedTLS
PSA via `ciphering_engine_nea2_psa` and `integrity_engine_nia2_psa`, and IPsec-MB via `ciphering_engine_nea2_ipsec_mb`
and `integrity_engine_nia2_ipsec_mb`. Phase 0 used the MbedTLS 2.28.8 paths (IPsec-MB was disabled and untested).
[Integrity engine selection] · [Cipher engine selection]

Under the unmodified in-tree defaults, the gNB CU-CP prefers `{NEA0, NEA2, NEA1, NEA3}` for ciphering ([gNB ciphering
preference]) and selects NEA0 immediately when it is first ([gNB algorithm selection]), while preferring `128-NIA2` for
integrity; the in-tree Open5GS configuration likewise lists `NEA0` first for NAS ciphering ([Open5GS NAS security
order]). Unmodified defaults therefore negotiate **NEA0 / 128-NIA2**. To run encrypted MVP traffic (**128-NEA2 /
128-NIA2**) against the in-tree gNB and Open5GS in Phase 1b, the test configuration must override
`cu_cp.security.nea_pref_list` (and Open5GS `ciphering_order`) to put NEA2 ahead of NEA0. Prior to AS security
activation, SRB0 is never protected and SRB1 runs without PDCP security applied; this is distinct from selecting
`NEA0`/`NIA0`, which TS 33.501 Annex D.1 and TS 38.331 §5.3.1.2 restrict to unauthenticated emergency or limited-service
sessions (outside MVP scope, and rejected by the in-tree gNB in [gNB NIA0 rejection]). The Phase 0 tests use loopback
security contexts. They establish bidirectional algorithm coverage in [#31], direction and tamper behaviour in [#26] and
[#30], and protected RRC transport in [#32].

The shared security build invokes `find_package(MbedTLS REQUIRED)`. Install the MbedTLS development package as described
in the [development environment](../dev-environment.md#install-native-build-dependencies). The Phase 0 baseline verified
2.28.8 in CI and in `ocudu-ue-dev:local`. [Security build definition]

## OCUDU changes and upstream follow-up

Phase 0 made three changes in shared OCUDU paths. [#185] fixes the PDCP RX COUNT default in
`include/ocudu/pdcp/pdcp_config.h` and restores the in-tree gNB's cutoff to `0xd0000000`. [#196] makes RLC diagnostics
role-aware across `include/ocudu/{rlc,pcap}/` and `lib/{rlc,pcap}/`. It modifies the public headers `rlc_factory.h`,
`rlc_metrics.h` and `rlc_pcap.h`, which may conflict on the next upstream `dev` merge. Both patches await upstream
submission. The [#185] description includes the draft bug report for [#34].

Commit `d22e54f11b` from [#198] wires UE integration tests into `tests/integrationtests/CMakeLists.txt` under
`ENABLE_UE` and is fork-only. [UE integration test wiring]

All merged Phase 0 deliverables on `main` through `3aecef9cf6`:

| Issue  | Merged PR and commit | Deliverable                                                                 |
| ------ | -------------------- | --------------------------------------------------------------------------- |
| [#21]  | [#174], `e144b4902a` | Standalone UE L2 link target                                                |
| [#22]  | [#177], `ba4a741693` | UE RLC factory wrapper                                                      |
| [#23]  | [#179], `511be3ed62` | UE PDCP configuration and entity factory                                    |
| [#24]  | [#183], `223a91d19a` | UE/gNB PDCP and RLC wiring fixture                                          |
| [#25]  | [#187], `bcc7653278` | Bidirectional grant pump and drop injection                                 |
| [#26]  | [#189], `bb933fbed0` | Bidirectional PDCP security and direction mismatch                          |
| [#27]  | [#191], `eb126ba31b` | RLC AM retransmission under loss                                            |
| [#28]  | [#190], `135ef6f478` | AM/UM segmentation and reassembly, with UM expiry assertion in `165d2712f7` |
| [#29]  | [#192], `82c691fb46` | PDCP discard and reordering timers                                          |
| [#30]  | [#193], `1e4c66fa42` | PDCP tamper and stale-COUNT tests                                           |
| [#31]  | [#194], `00162d466b` | Bidirectional algorithm and bearer matrix                                   |
| [#32]  | [#195], `fa73a0db7b` | RRC ASN.1 UPER and protected SRB1 round-trips                               |
| [#34]  | [#185], `19a152bb3f` | Shared PDCP RX COUNT default fix                                            |
| [#178] | [#196], `e271fad9eb` | Shared role-aware RLC diagnostics                                           |
| [#35]  | [#197], `b606efdeec` | Phase 0 exit review                                                         |
| [#33]  | [#198], `3aecef9cf6` | Long-run loopback stress executable and CMake wiring                        |

- **[#34] / [#185].** Upstream commit `cb833cdaca` made default-constructed `pdcp_custom_config_rx` inherit the TX hard
  COUNT cutoff of `UINT32_MAX - 1`. That also affected the RX config returned by `pdcp_make_default_srb_config()`.
  Commit `b7dada023c` isolated the shared fix and restored the RX hard cutoff of `0xd0000000` with a notification
  threshold of `0xc0000000`. The PR carried `type:upstream` and marked the fix for upstream. [PDCP COUNT defaults] ·
  [Default SRB config] · [COUNT regression test]
- **[#178] / [#196].** Shared commit `3a886ace69` introduced `rlc_entity_role` and made RLC logs, RLC-NR PCAP direction
  tags and RLC metrics role-aware in `lib/rlc/` and `lib/pcap/`. The separate `b81295e9dc` commit made the UE factory
  select the UE role and checked diagnostic output across TM, UM and AM. The PR carried `type:upstream` and marked the
  shared change for upstream. [RLC role] · [UE RLC factory] · [RLC log prefix] · [RLC metric identifiers] · [RLC PCAP
  direction] · [RLC diagnostics test]

Reapply the PDCP and RLC fixes as separate patches on upstream OCUDU when opening upstream PRs or MRs. The human
contributor reviews and certifies each patch with their own DCO `Signed-off-by` and includes the required AI attribution
for assisted patches. [ADR 0001](../adr/0001-ocudu-baseline.md#consequences) ·
[UE contribution workflow](../workflow.md#dco-sign-off)

## gNB assumptions and Phase 1 integration

| Finding                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                 | Phase 1 disposition                                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| **RLC log, PCAP and metric labels.** [#178] makes UE TX uplink and UE RX downlink in diagnostics, including role information in metrics.                                                                                                                                                                                                                                                                                                                                                                                | Resolved by [#196].                                                                                                                                                                                                                                                                                                                                                                                                                                                                             |
| **PDCP log labels.** The shared TX constructor hard-codes `"DL"` and RX hard-codes `"UL"`. The logger formats the supplied label verbatim. [PDCP TX label] · [PDCP RX label] · [PDCP logger]                                                                                                                                                                                                                                                                                                                            | Low-priority diagnostics follow-up. A role-aware change like [#178] would correct the labels. Cryptographic direction comes from the bearer configuration. [UE PDCP direction config]                                                                                                                                                                                                                                                                                                           |
| **Uplink-only ROHC.** TX creates a compressor only for full ROHC. RX creates a decompressor for any configured ROHC mode, including uplink-only. TS 38.323 §5.7.3 (_Protocol parameters_) places uplink-only compression on UE TX and decompression on gNB RX. [PDCP compressor guard] · [PDCP decompressor guard]                                                                                                                                                                                                      | The MVP leaves `header_compression` unset. Before enabling ROHC after MVP, make the compressor and decompressor guards depend on the configured direction and test both roles. [UE PDCP direction config]                                                                                                                                                                                                                                                                                       |
| **F1-U/CU-UP delivery plumbing.** The gNB maps NR-U delivery status from F1-U to `pdcp_tx_lower_interface`. The corresponding local RLC callbacks belong to `rlc_tx_upper_layer_data_notifier`. PDCP uses these events for TX state and discards, stopping configured discard timers on UM transmission or AM delivery. Retransmitted-PDCP-SDU notifications apply to AM DRBs. [F1-U delivery status] · [CU-UP PDCP adapter] · [PDCP TX notification interface] · [RLC TX data notifier] · [PDCP notification handlers] | Wire local RLC transmit, delivery and applicable retransmit notifications directly to PDCP, following the loopback adapter. Provide initial and updated DRB buffer allowance locally and omit the F1-U status transport. UE MAC pulls RLC PDUs under uplink grants, delivers downlink PDUs, and uses the RLC buffer-state interface for scheduling and buffer status reporting. [Loopback PDCP/RLC adapter] · [Initial DRB buffer allowance] · [RLC TX and MAC interfaces] · [RLC RX interface] |
| **RLC AM max retransmissions.** The separate `rlc_tx_upper_layer_control_notifier` reports `on_max_retx(rb_id)` and `on_protocol_failure(rb_id)`. AM raises `on_max_retx` at the configured threshold. TS 38.331 §5.3.10.3 (_Detection of radio link failure_) treats the applicable RLC indication as an RLF trigger. §5.3.7 (_RRC connection re-establishment_) governs whether re-establishment can proceed. [RLC TX control notifier] · [RLC AM max-retransmission callback]                                        | Route `on_max_retx` to UE RRC, with the bearer identity. RRC owns failure handling and any re-establishment decision. RLC continues to own STATUS-driven ARQ and MAC continues to supply grants.                                                                                                                                                                                                                                                                                                |
| **RRC test doubles.** Shared uplink builders provide `RRCSetupRequest`, `RRCSetupComplete` and `UECapabilityInformation`. [#32] added local downlink builders for `RRCSetup` and `RRCReconfiguration`. The shared reconfiguration validator's byte-buffer overload defaults `contains_nas_pdu` to `true`. [Shared RRC builders] · [Loopback RRC builders] · [Shared RRC validators]                                                                                                                                     | Add UE-perspective builders and validators in Phase 1a, including reconfigurations with no NAS PDU.                                                                                                                                                                                                                                                                                                                                                                                             |
| **Default gNB / Open5GS ciphering preference.** The in-tree gNB CU-CP lists `NEA0` first in `nea_preference_list` and Open5GS lists `NEA0` first in `ciphering_order`, so unmodified defaults negotiate `NEA0 / 128-NIA2`. [gNB ciphering preference] · [gNB algorithm selection] · [Open5GS NAS security order]                                                                                                                                                                                                        | In Phase 1b E2E tests, either explicitly document `NEA0 / 128-NIA2` or override `cu_cp.security.nea_pref_list` and Open5GS `ciphering_order` to put `128-NEA2` first.                                                                                                                                                                                                                                                                                                                           |
| **NIA0 receive MAC check.** `integrity_engine_generic` verifies a zero MAC-I on RX instead of skipping MAC verification as specified in TS 33.501 Annex D.1. [Generic integrity engine]                                                                                                                                                                                                                                                                                                                                 | No action for MVP (NIA0 is outside MVP scope and rejected by the gNB in [gNB NIA0 rejection]); track as an upstream follow-up if unauthenticated emergency/limited-service mode is added later.                                                                                                                                                                                                                                                                                                 |
| **Unconfigured SRB RX rejects `SecurityModeCommand`.** PDCP drops SRB PDUs with a nonzero MAC-I before UE RRC can read the command and learn the selected integrity algorithm. `smc_transition` serves the gNB receive path. [Unconfigured SRB RX] · [SMC transition engine] · [gNB SMC transition]                                                                                                                                                                                                                     | In [#54] and [#57], support the UE receive procedure in TS 38.331 §5.3.4.3. Let RRC read the selected algorithm and have lower layers verify the command's integrity before completing security activation.                                                                                                                                                                                                                                                                                     |
| **SDAP header ciphering boundary.** PDCP TX and RX start ciphering and deciphering immediately after the two- or three-byte PDCP header. TS 38.323 §5.8 keeps any configured SDAP data header clear. Symmetric loopback and the unmodified gNB with SDAP headers absent hide the mismatch. [PDCP TX ciphering offset] · [PDCP RX deciphering offset]                                                                                                                                                                    | In [#59] and [#61], account for configured SDAP data headers in the ciphering offset and test with the headers present.                                                                                                                                                                                                                                                                                                                                                                         |

## References consulted

The issue and its review comments, the linked Phase 0 issue and PR records, the CI run logs and the in-tree sources
above provide the implementation evidence. The clauses were checked against the private
[pinned specification baseline](../spec-baseline.md) using TS 33.501 v18.12.0, TS 38.323 v18.5.0, TS 38.322 v18.2.0 and
TS 38.331 v18.8.0. No external implementation source was consulted.

[#21]: https://github.com/FregataOrg/ocudu-ue/issues/21
[#22]: https://github.com/FregataOrg/ocudu-ue/issues/22
[#23]: https://github.com/FregataOrg/ocudu-ue/issues/23
[#24]: https://github.com/FregataOrg/ocudu-ue/issues/24
[#25]: https://github.com/FregataOrg/ocudu-ue/issues/25
[#26]: https://github.com/FregataOrg/ocudu-ue/issues/26
[#27]: https://github.com/FregataOrg/ocudu-ue/issues/27
[#28]: https://github.com/FregataOrg/ocudu-ue/issues/28
[#29]: https://github.com/FregataOrg/ocudu-ue/issues/29
[#30]: https://github.com/FregataOrg/ocudu-ue/issues/30
[#31]: https://github.com/FregataOrg/ocudu-ue/issues/31
[#32]: https://github.com/FregataOrg/ocudu-ue/issues/32
[#33]: https://github.com/FregataOrg/ocudu-ue/issues/33
[#34]: https://github.com/FregataOrg/ocudu-ue/issues/34
[#35]: https://github.com/FregataOrg/ocudu-ue/issues/35
[#54]: https://github.com/FregataOrg/ocudu-ue/issues/54
[#57]: https://github.com/FregataOrg/ocudu-ue/issues/57
[#59]: https://github.com/FregataOrg/ocudu-ue/issues/59
[#61]: https://github.com/FregataOrg/ocudu-ue/issues/61
[#178]: https://github.com/FregataOrg/ocudu-ue/issues/178
[#174]: https://github.com/FregataOrg/ocudu-ue/pull/174
[#177]: https://github.com/FregataOrg/ocudu-ue/pull/177
[#179]: https://github.com/FregataOrg/ocudu-ue/pull/179
[#183]: https://github.com/FregataOrg/ocudu-ue/pull/183
[#185]: https://github.com/FregataOrg/ocudu-ue/pull/185
[#187]: https://github.com/FregataOrg/ocudu-ue/pull/187
[#189]: https://github.com/FregataOrg/ocudu-ue/pull/189
[#190]: https://github.com/FregataOrg/ocudu-ue/pull/190
[#191]: https://github.com/FregataOrg/ocudu-ue/pull/191
[#192]: https://github.com/FregataOrg/ocudu-ue/pull/192
[#193]: https://github.com/FregataOrg/ocudu-ue/pull/193
[#194]: https://github.com/FregataOrg/ocudu-ue/pull/194
[#195]: https://github.com/FregataOrg/ocudu-ue/pull/195
[#196]: https://github.com/FregataOrg/ocudu-ue/pull/196
[#197]: https://github.com/FregataOrg/ocudu-ue/pull/197
[#198]: https://github.com/FregataOrg/ocudu-ue/pull/198
[#199]: https://github.com/FregataOrg/ocudu-ue/pull/199
[gNB ciphering preference]: ../../../apps/units/o_cu_cp/cu_cp/cu_cp_unit_config.h#L252-L255
[gNB algorithm selection]: ../../../lib/security/security.cpp#L42-L45
[gNB NIA0 rejection]: ../../../lib/security/security.cpp#L22-L25
[Open5GS NAS security order]: ../../../docker/open5gs/open5gs-5gc.yml#L191-L192
[UE pull request run 47758036677]: https://github.com/FregataOrg/ocudu-ue/actions/runs/47758036677
[UE nightly run 47758451533]: https://github.com/FregataOrg/ocudu-ue/actions/runs/47758451533
[UE nightly run 47847093207]: https://github.com/FregataOrg/ocudu-ue/actions/runs/47847093207
[Nightly coverage configuration]: ../../../.github/workflows/ue_nightly.yml#L104-L109
[UE test registration]: ../../../tests/unittests/ue/CMakeLists.txt#L39-L53
[Loopback test targets]: ../../../tests/unittests/ue/loopback/CMakeLists.txt#L4-L47
[Top-level GoogleTest wrapper]: ../../../CMakeLists.txt#L535-L550
[Deterministic fixture]: ../../../tests/test_doubles/ue/ue_test_fixture.h#L46-L58
[UE PDCP direction config]: ../../../lib/ue/pdcp/ue_pdcp_config.cpp#L19-L34
[Security tests]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_security_test.cpp#L94-L159
[UE PDCP configuration test]: ../../../tests/unittests/ue/pdcp/ue_pdcp_config_test.cpp#L91-L100
[Tamper tests]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_tamper_test.cpp#L155-L245
[Matrix parameters]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_matrix_test.cpp#L31-L67
[Matrix test]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_matrix_test.cpp#L88-L176
[Link-pump tests]: ../../../tests/unittests/ue/loopback/loopback_link_test.cpp#L59-L213
[RLC grant sweep]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rlc_segmentation_test.cpp#L105-L141
[UM segment-loss test]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rlc_segmentation_test.cpp#L154-L208
[AM segment-loss test]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rlc_segmentation_test.cpp#L213-L252
[AM recovery tests]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rlc_am_test.cpp#L46-L186
[PDCP timer tests]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_pdcp_timers_test.cpp#L76-L161
[RRC round-trip tests]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rrc_test.cpp#L78-L167
[Integrity engine selection]: ../../../lib/security/security_engine_impl.cpp#L32-L62
[Cipher engine selection]: ../../../lib/security/security_engine_impl.cpp#L64-L85
[NEA1 engine]: ../../../lib/security/ciphering_engine_nea1.cpp#L22-L31
[NEA2 engine]: ../../../lib/security/ciphering_engine_nea2.cpp#L24-L55
[NEA3 engine]: ../../../lib/security/ciphering_engine_nea3.cpp#L21-L30
[SNOW 3G cipher helper]: ../../../include/ocudu/security/ciphering.h#L20-L89
[ZUC cipher helper]: ../../../include/ocudu/security/ciphering.h#L244-L318
[Generic integrity engine]: ../../../lib/security/integrity_engine_generic.cpp#L27-L101
[SNOW 3G integrity helper]: ../../../include/ocudu/security/integrity.h#L23-L53
[ZUC integrity helper]: ../../../include/ocudu/security/integrity.h#L310-L381
[NIA2 CMAC engine]: ../../../lib/security/integrity_engine_nia2_cmac.cpp#L26-L84
[NIA2 AES fallback]: ../../../lib/security/integrity_engine_nia2_non_cmac.cpp#L25-L109
[Security build definition]: ../../../lib/security/CMakeLists.txt#L9
[PDCP COUNT defaults]: ../../../include/ocudu/pdcp/pdcp_config.h#L80-L103
[Default SRB config]: ../../../include/ocudu/pdcp/pdcp_config.h#L202-L227
[COUNT regression test]: ../../../tests/unittests/ue/pdcp/ue_pdcp_config_test.cpp#L136-L155
[RLC role]: ../../../include/ocudu/rlc/rlc_entity_role.h#L12
[UE RLC factory]: ../../../lib/ue/rlc/ue_rlc_factory.cpp#L133
[RLC log prefix]: ../../../lib/rlc/rlc_bearer_logger.h#L20-L38
[RLC metric identifiers]: ../../../lib/rlc/rlc_bearer_metrics_collector.cpp#L17-L20
[RLC PCAP direction]: ../../../lib/pcap/pcap_rlc_pdu_context.cpp#L10-L62
[RLC diagnostics test]: ../../../tests/unittests/ue/rlc/ue_rlc_factory_test.cpp#L247-L302
[PDCP TX label]: ../../../lib/pdcp/pdcp_entity_tx.cpp#L32
[PDCP RX label]: ../../../lib/pdcp/pdcp_entity_rx.cpp#L29
[PDCP logger]: ../../../lib/pdcp/pdcp_bearer_logger.h#L19-L23
[PDCP compressor guard]: ../../../lib/pdcp/pdcp_entity_tx.cpp#L872-L878
[PDCP decompressor guard]: ../../../lib/pdcp/pdcp_entity_rx.cpp#L670-L675
[Unconfigured SRB RX]: ../../../lib/pdcp/pdcp_entity_rx.cpp#L728-L741
[SMC transition engine]: ../../../lib/security/security_engine_impl.cpp#L32
[gNB SMC transition]: ../../../lib/rrc/ue/rrc_ue_impl.cpp#L134-L147
[PDCP TX ciphering offset]: ../../../lib/pdcp/pdcp_entity_tx.cpp#L862-L863
[PDCP RX deciphering offset]: ../../../lib/pdcp/pdcp_entity_rx.cpp#L756-L757
[F1-U delivery status]: ../../../lib/f1u/cu_up/f1u_bearer_impl.cpp#L98-L159
[CU-UP PDCP adapter]: ../../../lib/cu_up/adapters/f1u_adapters.h#L36-L64
[PDCP TX notification interface]: ../../../include/ocudu/pdcp/pdcp_tx.h#L67-L126
[RLC TX data notifier]: ../../../include/ocudu/rlc/rlc_tx.h#L92-L120
[PDCP notification handlers]: ../../../lib/pdcp/pdcp_entity_tx.cpp#L1081-L1219
[Loopback PDCP/RLC adapter]: ../../../tests/test_doubles/ue/ue_gnb_loopback.h#L167-L251
[Initial DRB buffer allowance]: ../../../tests/test_doubles/ue/ue_gnb_loopback.h#L505-L507
[RLC TX and MAC interfaces]: ../../../include/ocudu/rlc/rlc_tx.h#L144-L185
[RLC RX interface]: ../../../include/ocudu/rlc/rlc_rx.h#L39-L51
[RLC TX control notifier]: ../../../include/ocudu/rlc/rlc_tx.h#L123-L137
[RLC AM max-retransmission callback]: ../../../lib/rlc/rlc_tx_am_entity.cpp#L999-L1004
[Shared RRC builders]: ../../../tests/test_doubles/rrc/rrc_test_messages.cpp#L18-L108
[Loopback RRC builders]: ../../../tests/unittests/ue/loopback/ue_gnb_loopback_rrc_test.cpp#L24-L44
[Shared RRC validators]: ../../../tests/test_doubles/rrc/rrc_test_message_validators.h#L34-L46
[UE integration test wiring]: ../../../tests/integrationtests/CMakeLists.txt#L15-L17
