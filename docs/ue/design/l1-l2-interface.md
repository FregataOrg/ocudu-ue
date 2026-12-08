<!--
SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
SPDX-License-Identifier: BSD-3-Clause-Open-MPI
-->

# UE L1/L2 interface v1

The [interface header](../../../include/ocudu/ue/l1_l2/ue_l1_l2_interface.h) is shared by virtual L1 and UE PHY. The
maintainer approved the recommendation and architecture refinements in [#36]. [#37] governs the executor contract. This
note records the subsequent review corrections.

## Decisions

| Question                 | Decision                                                                                 |
| ------------------------ | ---------------------------------------------------------------------------------------- |
| Q1 · Names               | `ocudu::oue::ue_l1_gateway` and `ocudu::oue::ue_l1_notifier` in `ocudu_ue_l1_l2`.        |
| Q2 · DL HARQ             | One post-decode `on_dl_pdsch` carries the CRC result and optional HARQ metadata.         |
| Q3 · Search              | A `ctrl` result reports found, not found, timeout or aborted. Only found has candidates. |
| Q4 · MIB                 | Report the 24-bit MIB, SSB index, half-frame bit, 10-bit SFN and decoded `k_SSB`.        |
| Q5 · Configuration       | UE-owned snapshots use common values from MIB/SIB1 and dedicated values from RRC.        |
| Q6 · PRACH               | Use the RAN PRACH types and name the selected PRACH occasion in the TX request.          |
| Q7 · Msg3                | MAC decodes the RAR grant and requests initial Msg3. L1 reports DCI-scheduled grants.    |
| Q8 · UCI                 | MAC submits tagged ACK/NACK and positive SR. L1 builds and places the UCI.               |
| Q9 · Link monitoring     | L1 reports sync status on `ctrl`. RRC owns N310, N311 and T310.                          |
| Q10 · RNTIs              | MAC replaces the persistent typed set on `rt` and specifies its first monitoring slot.   |
| Q11 · Time and executors | L1 runs the slot clock and reports absolute slots after applying DCI timing offsets.     |
| Q12 · Cells              | Cell-scoped messages carry a UE-local handle. The single-cell case uses handle 0.        |
| Q13 · FAPI               | Hook at `phy_fapi_adaptor`. FAPI types stay inside the virtual L1 adaptor.               |
| Q14 · Delivery           | An umbrella header, INTERFACE target, this note and a standalone include test.           |

Reasons not stated elsewhere in this note: the two class names carry the direction, which keeps `link_direction` free
(Q1). The bounded search result keeps its storage predictable (Q3). RRC uses the PBCH timing without parsing PHY bits
(Q4). The RAR grant has one decoder, MAC (Q7).

### RNTI monitoring and cell handles

MAC owns the monitored set and issues every change on `rt`. RRC requests SI and paging monitoring through MAC. TS 38.321
§5.3.1 and §5.5 assign MAC responsibility for receiving BCCH on DL-SCH and for paging. L1 copies up to eight entries
into fixed-capacity storage before returning. The set applies to all PDCCH monitoring occasions from the specified first
slot and remains in effect until another set takes effect. An empty set disables monitoring.

L1 holds at most one set that has not yet taken effect, and a new call replaces it. A first slot that is not in the
future applies from the next slot L1 processes. Each call therefore carries the complete set wanted from its first slot.
MAC does not issue a set with a later first slot while an earlier one is pending, and it reissues a displaced later
change once the replacing set has taken effect.

L1 monitors and descrambles PDCCH only for entries of this set. The C-RNTI in the dedicated snapshot never starts or
stops monitoring. It names the RNTI the dedicated configuration applies to: L1 uses that configuration for a type-C
entry whose value equals it, and the common configuration for any other entry. A snapshot without a valid C-RNTI
releases the dedicated configuration.

Q10-B retains persistent updates on state transitions. The review replaces its untyped span with fixed-capacity entries
tagged SI, P, RA, TC or C, moves the call from `ctrl` to `rt`, and gives MAC sole ownership and a defined activation
slot. RA-RNTI, TC-RNTI and C-RNTI values overlap (TS 38.321 Table 7.1-1). L1 uses the type to select the DCI layout (TS
38.212 §7.3.1.1.1 and §7.3.1.2.1) and search-space sets (TS 38.213 §10.1).

TS 38.321 §5.1.4 opens `ra-ResponseWindow` at the first eligible PDCCH occasion. TS 38.213 §8.2 defines eligibility in
symbols after PRACH and allows the first occasion to be in the same slot. An update issued in the PRACH slot that first
takes effect in the following slot could miss it. MAC arms RA-RNTI monitoring when it schedules PRACH and submits the
set before the first slot it covers, selecting a slot no later than the slot of the first eligible occasion. The slot
uses the same clock as `on_slot_indication`. MAC still evaluates the window at its specified occasion.

RRC assigns `ue_cell_id_t` when selecting a cell. In v1 the selected cell uses `UE_PCELL_ID` (0). Before selection L1
reports up to eight candidates with that default placeholder and RRC distinguishes them by their search parameters, such
as PCI, SSB ARFCN and SCS. The cell search request and full L1 reset are cell-independent.

### Slot clock and executors

From the moment the stack starts the L1 clock, L1 issues `on_slot_indication` for every slot of its local slot clock.
This continues before synchronisation, during cell search, radio-link-failure recovery and handover, so RRC timers such
as T311 and T304 and NAS timers keep running. Before synchronisation, L1 numbers slots locally. Phase 1 uses one
continuous clock shared with the gNB at a fixed numerology, so its slot numbering has no discontinuity.

After synchronisation the indication names the current air slot. When L1 re-times at first synchronisation, a change of
serving cell or a numerology change, slot numbering is discontinuous.

L1 marshals RT callbacks onto `rt`. RT requests and callbacks are allocation-free and never block on `ctrl`. The stack
counts elapsed 1 ms subframes on `rt`, including across SFN wrap and any skipped indication due to overrun, and defers
`timer_manager::tick()` to `ctrl` ([#37]). At 30 kHz there are two slots per subframe (TS 38.211 §4.3.1 and Table
4.3.2-1). MAC timers count slots on `rt`.

### Configuration snapshots

The MIB-only snapshot carries the common SCS, DMRS-TypeA position and CORESET#0/SearchSpace#0 indices. SIB1 supplies the
carrier and initial DL/UL BWPs, common time-domain allocations, PRACH, PUCCH and any TDD pattern. The dedicated snapshot
contains C-RNTI, PDCCH (CORESETs and search spaces), PDSCH/PUSCH, the HARQ-ACK codebook, and dedicated PUCCH.

The dedicated snapshot carries one `ue_pdsch_config` for C-RNTI reception when RRC configures PDSCH for the BWP. It
includes the MCS table, VRB-to-PRB interleaver, resource allocation type, RBG size, DM-RS for mapping types A and B,
data scrambling identity, time-domain allocation list, aggregation factor and PRB bundling. TS 38.331 §6.3.2 requires
resource allocation type, RBG size and the bundling mode in `PDSCH-Config`. The absent-field values are 64QAM,
non-interleaved mapping, one transmission and two PRBs for an unspecified bundle size. A configured DM-RS entry defaults
to type 1, position 2 and one front-loaded symbol. An unset scrambling identity uses the serving-cell PCI where
applicable (TS 38.211 §7.3.1.1 and §7.4.1.1.1). An unset dedicated DM-RS entry and an empty dedicated time-domain list
leave the applicable fallback to TS 38.214 §5.1.6.2 and Table 5.1.2.1.1-1, respectively. The v1 snapshot omits TCI
states, rate-match patterns, ZP CSI-RS, two-codeword scheduling, DCI 1_2 fields, PT-RS and later DM-RS extensions. It
also omits the `PDSCH-ServingCellConfig` parameters (`xOverhead`, CBG transmission, the number of HARQ processes and the
maximum number of MIMO layers) and the Release 16 and 17 additions to `PDSCH-Config`, including the repetition scheme
that gives the reused time-domain allocation type its repetition number. Dedicated radio link monitoring configuration
is also outside v1.

The PUCCH snapshot includes ordered resource sets and their payload limits, individual resource parameters,
`dl-DataToUL-ACK`, a list of up to eight `ue_sr_resource_config` entries, and an optional `ue_pucch_format_config` for
each of formats 1 to 4. L1 uses the set limits and resource parameters for selection and the format's `maxCodeRate` to
size the transmission for formats 2 to 4 (TS 38.213 §9.2.1 and §9.2.5, TS 38.331 §6.3.2). The format settings also carry
repetition, inter-slot hopping, additional DMRS, π/2-BPSK and simultaneous HARQ-ACK/CSI where applicable. Converters
keep overlapping fields in the format and resource configuration consistent. The v1 snapshot leaves out dedicated PUCCH
power control and spatial relations, the multi-CSI PUCCH resource list, SPS-specific feedback resources and extensions
for multiple PUCCH configurations, including separate priority-specific code rates. CSI measurements and report
configuration also remain future extensions.

The `configure_cell_*` calls run on `ctrl` and return without waiting. L1 prepares the snapshot off its real-time path,
publishes the complete snapshot at one of its own slot boundaries and reclaims the replaced one off `rt`. The stack does
not post L1 configuration to `rt`, and the `ctrl` to `rt` handoff in [#37] does not carry it. How the stack learns that
a snapshot became active is an open point.

#### UE snapshot ownership and upstream sync

On 2026-12-08 the maintainer decided in PR #200 to follow the upstream configuration split, replacing the configuration
reuse recommended in Q5. Upstream work item 213 narrows gNB structures to the configurations the gNB supports and stores
values shared by UEs once per cell. Commit `3673045152` moves dedicated PDSCH out of `serving_cell_config` and commit
`6d15adff18` removes the RRC-shaped PUCCH format and SR resource structures. The gNB builds over-the-air RRC from its
internal configuration. The UE takes received RRC as input and builds an L1-ready snapshot. The UE owns its snapshot
types and reuses RAN value types where their meaning matches. gNB scheduler aggregates and RRM structures are excluded
from new snapshot types.

The control-side snapshots retain transitional reuse of `dl_config_common` and `ul_config_common` from
`scheduler/config/bwp_configuration.h` (including `frequency_info_dl`, `frequency_info_ul`, `freq_band_indicator`,
`bcch_config`, `bwp_downlink_common`, `bwp_uplink_common`, `pdcch_config_common`, `pdsch_config_common`,
`pusch_config_common` and `pucch_config_common`), `pdcch_config` from `scheduler/config/serving_cell_config.h`, and
`pusch_config` from `ran/pusch/pusch_configuration.h`. These aggregates carry the gNB subset only, and `pdcch_config`
and `frequency_info_ul` have TODO gaps. The RBG size is a value enum from `scheduler/result/resource_block_group.h`,
reused as a value type although it sits in a scheduler header. PUCCH resource IDs use `pucch_res_id_t`, which the gNB
reads as a cell-wide index. The UE reads its dedicated part as the resource ID signalled in RRC
(`pucch_res_id_t::make_ded`). The `ocudu_ue_l1_l2` target is an INTERFACE library with header dependencies. Under
[ADR 0001](../adr/0001-ocudu-baseline.md), an upstream sync touching any of these headers must state the impact on the
UE and identify the UE code it adapts. Replacement of the transitional aggregates is decided with the upstream sync
plan.

The converters are tracked in [#55] (common snapshot from MIB/SIB1) and in [#56] and [#59] (dedicated snapshot from
RRCSetup and RRCReconfiguration). They follow these rules.

- Split the snapshots by source. In v1, common values come from MIB/SIB1 and dedicated values from dedicated RRC. A
  value stored once per cell by the gNB belongs in the dedicated snapshot when it arrives in dedicated RRC.
- For every unsupported or out-of-range value, explicitly decide whether the applicable RRC rules permit ignoring the
  field or require rejecting the message. Publish only values L1 can represent. For v1 NR SA, when the UE cannot comply
  with a reconfiguration on SRB1, it keeps the prior configuration and applies none of the rejected update. It enters
  RRC_IDLE or starts connection re-establishment according to its security and bearer state (TS 38.331 §5.3.5.8.2).
- Build a complete snapshot by applying the received delta to the stored configuration. Apply field and parent presence
  rules and need codes from TS 38.331 §6.1.2, including retention, release and field-specific handling of omissions.
- Test that a signalled non-default value such as the 256QAM MCS table reaches L1. The interface test verifies that the
  snapshot preserves the selected table.

`pucch_res_set_id` exposes two IDs within the four allowed by TS 38.331 §6.4. Msg1 SCS appears both in the common
snapshot and in the embedded `rach_config_common`. The snapshot's PRACH-specific `msg1_scs` carries the resolved value,
including 1.25/5 kHz, and the converter keeps the two fields consistent where the shared type can represent it.

## Spec interpretation notes

- **A1 · NDI and broadcast.** TS 38.321 §5.3.2.2 and §5.4.2.1 use raw NDI and process state to distinguish new data from
  retransmissions. Carry that raw bit in DL HARQ metadata and UL grants. SIB1, RAR and paging leave
  `ue_dl_pdsch_indication::harq` empty so they bypass unicast HARQ state.
- **A2 · Soft buffers.** L1 mirrors NDI/TBS for soft combining. MAC decides delivery, duplicate handling and ACK.
  `flush_dl_harq(cell)` clears L1 DL combining state on MAC reset (TS 38.321 §5.12), alignment expiry (§5.2) or
  contention failure (§5.1.5). A CRC success transfers an owned DL buffer. A failure carries an empty buffer. L1 and the
  stack must provision the DL buffers off `rt` and use a recycling path that is RT-safe.
- **A3 · UCI.** MAC tags each TB decision with its reception slot and HARQ process, omits suppressed feedback and
  requests positive SR (TS 38.321 §5.4.4). L1 uses retained DCI context such as DAI, PRI and first CCE for codebook
  order and resource selection (TS 38.213 §9.1.2, §9.1.3 and §9.2.1). L1 handles symbol overlap and the processing
  timeline for PUCCH and PUSCH (TS 38.213 §9.2.5 and §9.3). MAC submits tagged decisions by the TX deadline ([#50]).
  Codebook ordering and overlap handling are L1 work ([#115], [#117]). Q8 proposed reserving a CSI report field. The
  review removes it because L1 produces CSI under A3. The Msg3 request retains the encoded RAR CSI request bit, which is
  reserved in TS 38.213 §8.2.
- **A4 · RX deadlines.** L1 sends `on_slot_indication(n)` before RT indications with reception slot `n`. ADR 0003 covers
  an indication lost at admission, so MAC does not rely on having seen slot `n`. With an advertised result delay bound
  `d`, L1 delivers all PDSCH results for air slot `n` and UL grants for PDCCH slot `n` before
  `on_slot_indication(n + d + 1)`. MAC uses `rx_slot` for TS 38.321 §5.1.4 and §5.1.5, including the PDCCH reception
  slot on a DCI UL grant. If the last eligible reception slot is `w`, MAC can expire at the first slot indication after
  `w + d`. A UL grant must also arrive in time to meet the TX lead for its `tx_slot`.
- **Random access and allocation.** TS 38.321 §5.1.3 ties RA-RNTI to the selected PRACH occasion. MAC and L1 use
  `ra_helper::get_prach_occasion_slot_index` and `get_ra_rnti` from the native slot numerology. The reference is 15 kHz
  for long preambles and the PRACH SCS for short ones. TS 38.213 §8.1–§8.3 govern PRACH, the response window and Msg3.
  MAC decodes the 27-bit RAR grant, applies the Msg3 timing delta and gives L1 the resolved allocation, MCS, hopping,
  RAR TPC and CSI request. `on_ul_grant` covers DCI only, including TC-RNTI retransmissions of Msg3. TS 38.214 §5.1.2
  and §6.1.2 govern PDSCH and PUSCH resource allocation. §6.1.4 governs PUSCH sizing.
- **Timing advance and buffer lifetime.** The 12-bit RAR command and 6-bit MAC CE command carry the TAG and reception
  slot (TS 38.321 §6.2.3 and §6.1.3.4, TS 38.213 §4.2). MAC owns the contiguous UL HARQ buffer and keeps the borrowed
  bytes valid and unchanged through the TX slot. L1 finishes reading them by the end of that slot.
- **Acquisition and RLM.** PBCH timing comes from TS 38.212 §7.1.1. Report the full decoded `k_SSB` range (0–31),
  including the extra FR1 bit (TS 38.211 §7.4.3.1). In FR1 values above 23 signal that the SSB has no associated
  Type0-PDCCH CORESET (TS 38.213 §4.1, TS 38.331 §5.2.2.3.1). This corrects Q4's recommended `ssb_subcarrier_offset`,
  which represents physical offsets only up to 23. The 24-bit payload occupies the low bits (`pbch_mib_pack(...) >> 8`
  with the in-tree helper). TS 38.331 §5.2.2, §5.3.5, §6.2.2 and §6.3.2 govern the configuration inputs, and §5.3.10
  gives RRC the radio-link-failure procedure.
- **Phase 2b timing budget.** The PDSCH result delay, MAC ACK/NACK processing and TX lead must fit the scheduled `k1`
  turnaround (TS 38.214 §5.3). The corresponding PDCCH grant delay, MAC UL processing and TX lead must fit `k2` for
  PUSCH (TS 38.214 §6.4). Both budgets must account for the actual RX and TX symbols, numerologies and timing advance.

## Virtual L1 metadata and timing

The FAPI hook reuses the gNB DU-high/CU topology with a manual clock. UL PUSCH data supplies HARQ ID, RV, new-data flag
and TBS. The DL PDSCH codeword supplies RV/TBS and its optional context supplies HARQ ID and the new-data flag for
unicast. Virtual L1 starts the raw NDI bit at zero per `(cell, RNTI, direction, HARQ ID)` and flips it whenever a PDU
signals new data. The drop model ([#43]) runs after the NDI update and reports a dropped TB with `crc_ok = false` and an
empty buffer.

For each cell and RNTI, virtual L1 matches UL DCIs in PDCCH-slot order to dynamically granted PUSCH PDUs in PUSCH-slot
order and uses the air slot of `UL_DCI.request` for `rx_slot` ([#41]). This is a one-to-one match under the in-order
scheduling rule in TS 38.214 §6.1 (the rule precedes §6.1.1), within Phase 1's single-carrier scope with at most one
dynamic grant per RNTI per PDCCH slot and one PUSCH per RNTI per PUSCH slot. This excludes configured grants,
repetitions and the different-CORESET-pool out-of-order exceptions. The match runs on the scheduler output, before
monitoring or loss filters, so both streams stay aligned.

The initial RAR-granted Msg3 has no UL DCI and must bypass matching. The current FAPI translator omits the scheduler's
`msg3_delay` marker. It forwards `rapid` only when provided, and the four-step RAR path does not set it. Virtual L1
therefore treats a dynamically granted PUSCH PDU that finds no pending UL DCI for its cell and RNTI as the initial Msg3,
after it has read every FAPI message of that slot. The gNB emits `UL_DCI.request` for the PDCCH slot and the PUSCH PDU
for a slot that is not earlier, so a DCI-scheduled PUSCH always finds its DCI pending. TC-RNTI retransmissions carry a
DCI and stay in the matching stream. MAC still decodes the RAR for its TX request. DCI bit unpacking remains deferred to
[#110].

The gNB MAC emits the PUSCH PDU in `UL_TTI.request` when it processes the PUSCH slot. For single-SCS Phase 1 timing,
reporting the paired grant in its PDCCH air slot requires effective gNB L2 lead at the adaptor of at least the largest
configured `k2` in use, with same-slot input available before grant delivery. The shared slot clock ([#39]) provides
that lead. The dummy PHY config defaults to a six-slot advance for its gNB slot notifications. That is a configured
lead, not a guarantee of FAPI completion by air time. The scheduler cap `SCHEDULER_MAX_K2` is 11 slots. For example, if
a configuration uses k2 = 11 and delivers FAPI results six slots ahead, the shortfall is five slots. Virtual L1 reports
at least the shortfall in `max_dl_result_delay_slots` and includes any additional processing and handoff delay needed
for the A4 bound. It holds early grants until `on_slot_indication(rx_slot)` and delivers delayed grants within A4 and in
time for the TX lead. A configuration must satisfy both deadlines.

The DL path ([#40]) supplies optional unicast HARQ metadata, the decoded MIB fields and the `ctrl` MIB callback, and
honours the monitored set. It obtains `k1` through `pdsch_context::get_k1()`, the isolated `type:upstream` getter agreed
in [#36]. Virtual L1 sets `harq_feedback_slot = rx_slot + k1` from PDSCH metadata with HARQ feedback enabled, single
SCS, terrestrial timing and no PDSCH repetition. The UL path ([#41]) cross-checks the later UL allocation for HARQ-ACK
on PUCCH or UCI on PUSCH. PRI remains optional.

## Alternatives considered

- **Q2-A, separate DL assignment and decode callbacks.** A combined result avoids cross-callback correlation in both L1
  backends and keeps assignment metadata with the CRC decision.
- **Q5, reuse gNB scheduler aggregates.** Their supported subset and cell-level storage follow the gNB's scheduling
  needs. The UE needs to represent the configuration it receives in RRC, including dedicated values stored at cell level
  in the gNB. The aggregates' upstream removal also makes them unsuitable as the UE interface schema.
- **Q10-A, per-slot RX request.** Persistent updates avoid resending the same RNTIs each slot and avoid the heap
  allocation of a vector on `rt`.
- **Q12-A, omit cell handles until handover.** Carrying the handle in v1 keeps the cell-scoped signatures usable as
  [#92] adds neighbour routing.
- **Q13 hook, `mac_cell_result_notifier`.** Hooking at the FAPI adaptor keeps Phase 1 on the same boundary as Split 6.
- **Q13-B, derive `k1` from the future PUCCH alone.** The PDSCH result would have to wait for later UL metadata, and
  HARQ-ACK can also land on PUSCH.
- **MAC multiplexes UCI on PUSCH.** MAC supplies ACK/NACK and SR decisions. L1 has the symbol allocations and processing
  timeline needed to decide multiplexing.

## Open points

- **Slot-clock discontinuity.** The UE stack and L1 interface maintainers own the discontinuity signal. Decide the new
  L1 notifier method before [#92] and before Phase 2b synchronisation work. The extension preserves existing callers.
- **Multi-cell handles and measurements, [#92].** Decide who assigns handles for several cells, whether 0 denotes the
  PCell role or a persistent handle after handover, and how RRC configures neighbour frequencies and PCIs.
- **Configuration activation, [#38] and [#46].** Decide how the stack learns that a `configure_cell_*` snapshot became
  active at the slot boundary.
- **L1 clock lifecycle, [#38].** Decide how the stack starts and stops the L1 clock and which numerology the clock uses
  before synchronisation.

## Evolution

Give new fields defaults and new methods default bodies so existing implementations keep compiling. Changing an existing
signature or the meaning of a field requires a maintainer decision and a new interface version. A new enumerator, such
as a further RNTI type, is an extension, and an implementation rejects or ignores a value it does not handle.

Reserved extensions include neighbour measurement configuration, cell search cancellation, paging occasions for P-RNTI
monitoring, DRX monitoring gates, BWP switching, CSI and SRS configuration, PHR/`P_CMAX`, TPC and a TAG-scoped stop-UL
operation for `timeAlignmentTimer` expiry. The v1 RAR TPC field carries the initial Msg3 command.

## References consulted

- Issue [#36] and its approved decisions, the review of PR #200, and ADR 0003 as proposed in PR #201 for the [#37]
  executor contract.
- The in-tree RAN and scheduler configuration headers; gNB MAC slot results in `lib/mac/mac_dl/mac_cell_processor.cpp`;
  RA scheduling in `lib/scheduler/common_scheduling/ra_scheduler.cpp`; the FAPI P7 PDCCH/PUSCH headers and PUSCH
  translator; the dummy PHY adaptor configuration and implementation; and `include/ocudu/scheduler/sched_consts.h`.
- Upstream `origin/dev` (`24ba176906`), `lib/scheduler/config_refactor.md` for work item 213, and commits `3673045152`
  and `6d15adff18` for the PDSCH, PUCCH format and SR resource changes.
- Private pinned TS 38.211, TS 38.212, TS 38.213, TS 38.214, TS 38.321 and TS 38.331 from the
  [specification baseline](../spec-baseline.md). No external implementation files were consulted.

[#36]: https://github.com/FregataOrg/ocudu-ue/issues/36
[#37]: https://github.com/FregataOrg/ocudu-ue/issues/37
[#38]: https://github.com/FregataOrg/ocudu-ue/issues/38
[#39]: https://github.com/FregataOrg/ocudu-ue/issues/39
[#40]: https://github.com/FregataOrg/ocudu-ue/issues/40
[#41]: https://github.com/FregataOrg/ocudu-ue/issues/41
[#43]: https://github.com/FregataOrg/ocudu-ue/issues/43
[#46]: https://github.com/FregataOrg/ocudu-ue/issues/46
[#50]: https://github.com/FregataOrg/ocudu-ue/issues/50
[#55]: https://github.com/FregataOrg/ocudu-ue/issues/55
[#56]: https://github.com/FregataOrg/ocudu-ue/issues/56
[#59]: https://github.com/FregataOrg/ocudu-ue/issues/59
[#92]: https://github.com/FregataOrg/ocudu-ue/issues/92
[#110]: https://github.com/FregataOrg/ocudu-ue/issues/110
[#115]: https://github.com/FregataOrg/ocudu-ue/issues/115
[#117]: https://github.com/FregataOrg/ocudu-ue/issues/117
