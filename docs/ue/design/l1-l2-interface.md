<!--
SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
SPDX-License-Identifier: BSD-3-Clause-Open-MPI
-->

# UE L1/L2 interface v1

The [interface header](../../../include/ocudu/ue/l1_l2/ue_l1_l2_interface.h) is shared by virtual L1 and UE PHY.
The maintainer approved the decisions and refinements in [#36], with the executor contract in [#37].

## Decisions

| Question                 | Decision and rationale                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          |
| ------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Q1 · Names               | Use `ocudu::oue::ue_l1_gateway` and `ocudu::oue::ue_l1_notifier` through `ocudu_ue_l1_l2`. Direction is implicit in the interface, leaving the loopback `link_direction` name available to its existing users.                                                                                                                                                                                                                                                                                                                  |
| Q2 · DL HARQ             | Deliver a single `on_dl_pdsch` after decoding so assignment metadata and CRC travel together. L1 transfers ownership of a preallocated DL buffer on CRC success and reports an empty buffer on failure.                                                                                                                                                                                                                                                                                                                         |
| Q3 · Search              | `on_cell_search_result` reports `found`, `not_found`, `timeout` or `aborted` on `ctrl`. Results contain up to eight cells and only `found` carries candidates. The bound keeps result storage predictable during neighbor discovery.                                                                                                                                                                                                                                                                                            |
| Q4 · MIB                 | Keep the packed 24-bit BCCH-BCH payload in the low bits (`pbch_mib_pack(...) >> 8` with the in-tree helper). Provide the decoded SSB index, half-frame bit, 10-bit SFN and `k_SSB` separately so RRC can use PBCH timing without parsing PHY bits.                                                                                                                                                                                                                                                                              |
| Q5 · Configuration       | Apply common snapshots from MIB/SIB1 and dedicated snapshots from RRCReconfiguration. The MIB-only snapshot has the common SCS, DMRS-TypeA position and CORESET#0/SearchSpace#0 indices for SIB1. The SIB1 snapshot supplies carrier and initial BWP configs, common allocations, PRACH, PUCCH and any TDD pattern. The dedicated snapshot contains C-RNTI, PDCCH (CORESETs/search spaces), PDSCH/PUSCH, PUCCH sets/resources, `dl-DataToUL-ACK` and SR resources. Copy, publish and reclaim configuration on the control side. |
| Q6 · PRACH               | Use `rach_config_common` and `prach_subcarrier_spacing` (including 1.25 and 5 kHz). MAC and L1 compute the same RA-RNTI from the explicit occasion using `ra_helper::get_prach_occasion_slot_index` and `get_ra_rnti`. The request tags the occasion with the native slot numerology. The helper converts `t_id` to the PRACH reference numerology, 15 kHz for long preambles and the PRACH SCS for short ones.                                                                                                                 |
| Q7 · Msg3                | MAC decodes the 27-bit RAR grant and calls `send_pusch_tx` with the resolved frequency/time allocation, MCS, hopping flag, RAR TPC and CSI request. MAC applies the RAR timing including the Msg3 processing delta. `on_ul_grant` carries DCI-scheduled PUSCH only, including TC-RNTI retransmissions. This gives the RAR grant one source.                                                                                                                                                                                     |
| Q8 · UCI                 | MAC submits per-TB ACK/NACK decisions and positive SR via `send_pucch_tx`. L1 retains assignment metadata, selects the PUCCH resource, orders the codebook and handles overlap with PUSCH. The request groups up to 16 tagged ACK/NACK bits, optional SR and a reserved CSI field.                                                                                                                                                                                                                                              |
| Q9 · Link monitoring     | `on_sync_status(cell, rx_slot, status)` delivers each `in_sync` or `out_of_sync` report to RRC on `ctrl`. RRC owns N310, N311 and T310.                                                                                                                                                                                                                                                                                                                                                                                         |
| Q10 · RNTIs              | `set_monitored_rntis(cell, span)` replaces the persistent set on `ctrl`. L1 copies at most eight entries into fixed-capacity storage so RNTI transitions need no per-slot RX request. An empty set disables monitoring.                                                                                                                                                                                                                                                                                                         |
| Q11 · Time and executors | L1 emits slot `n` at air time on `rt` and resolves `k0`, `k1` and `k2` to absolute slots for DCI scheduling and feedback. Slot counts express lead time and DL delay in the serving-cell numerology. RT callbacks and requests are allocation-free and never block on `ctrl`. One slot clock also drives stack time.                                                                                                                                                                                                            |
| Q12 · Cells              | `ue_cell_id_t` is `uint8_t` with PCell `0` by default. Cell-scoped messages carry it so [#92] can route requests and measurements during handover. The search request and full L1 reset span cells.                                                                                                                                                                                                                                                                                                                             |
| Q13 · FAPI               | Hook at `phy_fapi_adaptor` to preserve the FAPI split and reuse the gNB DU-high/CU topology with a manual clock. The `mac_cell_result_notifier` hook bypasses FAPI and was rejected. Keep FAPI types inside the adaptor.                                                                                                                                                                                                                                                                                                        |
| Q14 · Delivery           | An umbrella header, INTERFACE target, this decision record and a standalone include test with concrete gateway/notifier implementations define the shared contract.                                                                                                                                                                                                                                                                                                                                                             |

## Spec interpretation notes

- **A1 · NDI and broadcast.** TS 38.321 §5.3.2.2 (HARQ process) and §5.4.2.1 (HARQ Entity) use raw NDI and
  process state to distinguish new data from retransmissions. Carry the raw bit in DL HARQ metadata and in UL grants
  so MAC uses the same procedure with both backends. Virtual L1 initializes one bit per `(cell, RNTI, direction,
  HARQ ID)` to zero, flips it whenever the FAPI PDU signals new data, and updates it before the [#43] drop model.
  `dl_pdsch_pdu::context` is `nullopt` for SIB1, RAR and paging. Leave `ue_dl_pdsch_indication::harq` empty for those
  receptions so they bypass unicast HARQ state.
- **A2 · Soft buffers.** L1 mirrors the NDI/TBS rule for keeping or clearing soft data. MAC decides delivery,
  duplicate handling and ACK. `flush_dl_harq(cell)` clears L1 DL combining state after MAC reset (§5.12, MAC Reset),
  alignment expiry (§5.2, Maintenance of Uplink Time Alignment) or contention failure (§5.1.5, Contention Resolution)
  in TS 38.321. `reset_l1` resets the entire L1 on `ctrl`.
- **A3 · UCI.** MAC identifies each TB by reception slot and HARQ process for ACK/NACK, omits suppressed feedback
  and requests positive SR as in TS 38.321 §5.4.4 (Scheduling Request). L1 applies TS 38.213 §9.1.2 and §9.1.3
  (Type-1 and Type-2 HARQ-ACK codebook determination) and §9.2.1 (PUCCH Resource Sets), using local DCI context such
  as DAI, PRI and first CCE. L1 uses symbol overlap and the processing timeline from §9.2.5 (UE procedure for
  reporting multiple UCI types) and §9.3 (UCI reporting in physical uplink shared channel) to decide multiplexing.
  PUSCH carries no MAC-supplied UCI field. [#50] submits per-TB decisions in time for the TX deadline, and [#115]
  and [#117] implement overlap handling in L1. A shared slot alone is insufficient for multiplexing.
- **A4 · RX deadlines.** All RT indications are marshalled onto `rt`. `on_slot_indication(n)` precedes any RT
  indication with reception slot `n`. With result delay bound `d`, L1 delivers all PDSCH results for air slot `n`
  and UL grants for PDCCH slot `n` before `on_slot_indication(n + d + 1)`. Virtual L1 uses `d = 0`.
  MAC uses `rx_slot` for TS 38.321 §5.1.4 (Random Access Response reception) and §5.1.5 (Contention Resolution),
  including the PDCCH reception slot on a DCI UL grant. If the last eligible reception slot is `w`, MAC can expire
  at the first slot indication after `w + d`. A DCI UL grant must also arrive in time to meet the TX lead for its
  absolute `tx_slot`. Use the single air clock through SFN wrap. The stack counts elapsed 1 ms subframes on `rt`
  even across skipped slots and defers `timer_manager::tick()` to `ctrl` ([#37]). At 30 kHz there are two slots per
  subframe. MAC timers count slots on `rt`.
- **Random access and allocation.** TS 38.321 §5.1.3 (Random Access Preamble transmission) ties RA-RNTI to the
  selected occasion. TS 38.213 §8.1 (Random access preamble), §8.2 (Random access response - Type-1 random access
  procedure) and §8.3 (PUSCH scheduled by RAR UL grant) govern PRACH, the response window and Msg3.
  TS 38.214 §5.1.2 and §6.1.2 (Resource allocation) govern PDSCH/PUSCH scheduling offsets and §6.1.4
  (Modulation order, redundancy version and transport block size determination) governs PUSCH sizing.
- **Timing advance and buffer lifetime.** The absolute RAR command and relative MAC CE command have 12-bit and 6-bit
  encodings, respectively. Carry the encoded value with the TAG and reception slot. L1 applies TS 38.213 §4.2
  (Transmission timing adjustments). MAC owns the contiguous UL HARQ buffer, keeps the span valid and unmodified
  through the TX slot, and may recycle it after that slot. L1 finishes reading by the end of the slot, even if it
  later reports RX data to the gNB.
- **Control and monitoring.** TS 38.213 §4.1 (Cell search) and §10.1 (UE procedure for determining physical downlink
  control channel assignment) inform acquisition and monitoring. TS 38.331 §5.2.2 (System information acquisition),
  §5.3.5 (RRC reconfiguration), §6.2.2 (Message definitions) and §6.3.2 (Radio resource control information elements)
  govern the common and dedicated configuration inputs. TS 38.212 §7.1.1 (PBCH payload generation) defines the
  extra PBCH bits. TS 38.331 §5.3.10 (Radio link failure related actions) puts the RLF procedure in RRC.
  `configure_cell_*` and `set_monitored_rntis` run only on `ctrl`. Publish complete snapshots at a defined slot
  boundary via the asynchronous `ctrl`/`rt` handoff in [#37]. RNTI changes from MAC must take effect before the
  first relevant PDCCH occasion. Config structs contain `std::vector`, so the slot path consumes prepared state.

## Virtual L1 metadata and dependencies

Read grant and assignment parameters from FAPI PDUs. UL PUSCH data provides HARQ ID, RV, new-data flag and TBS.
The DL PDSCH codeword provides RV/TBS and its optional context provides HARQ ID and the new-data flag. The PDCCH
reception slot belongs to `UL_DCI.request`, while `UL_TTI.request` identifies the future PUSCH slot. Correlate their
metadata in the adaptor and publish at PDCCH air time. DCI bit unpacking belongs to [#110].

[#40] adds `unsigned get_k1() const` to `ocudu::pdsch_context` in an isolated `type:upstream` commit. Virtual L1
sets `harq_feedback_slot = rx_slot + k1` as soon as it handles the PDSCH metadata. Phase 1a assumes no PDSCH
repetition, HARQ feedback enabled, single SCS and terrestrial timing. [#41] step 4 cross-checks the later
`UL_TTI.request` for HARQ-ACK on PUCCH **or** UCI on PUSCH. The PRI is optional, as FAPI may lack it.

`ran/pdcch/search_space.h` includes `scheduler/sched_consts.h`. The public common BWP/carrier config aggregates
and dedicated PDSCH config live in `scheduler/config/` in this tree. The interface reuses those public definitions
alongside the RAN types to avoid a parallel schema. These are header dependencies. `ocudu_ue_l1_l2` links no libraries.

Keep extension points in the owning operation. Cell search can gain cancellation using its existing `aborted`
result. Config can gain paging occasions for P-RNTI monitoring, a DRX monitoring gate and BWP switching.
UL scheduling and timing control can gain later TPC, PHR/`P_CMAX` inputs and a TAG-scoped stop-UL operation for
`timeAlignmentTimer` expiry. The v1 RAR TPC field carries the initial Msg3 command.

## References consulted

- Approved issue bodies and threads [#36] and [#37], layout decision [#4], and downstream plans
  [#38], [#39], [#40], [#41], [#42], [#43], [#44], [#45], [#46], [#47], [#48], [#49], [#50], [#51], [#52],
  [#53], [#55], [#64], [#92], [#110], [#112], [#115] and [#117].
- Private pinned specifications listed in the [baseline](../spec-baseline.md). Consulted TS 38.212, TS 38.213,
  TS 38.214, TS 38.321 and TS 38.331 for the clauses above. No external implementation files were consulted.

[#4]: https://github.com/FregataOrg/ocudu-ue/issues/4
[#36]: https://github.com/FregataOrg/ocudu-ue/issues/36
[#37]: https://github.com/FregataOrg/ocudu-ue/issues/37
[#38]: https://github.com/FregataOrg/ocudu-ue/issues/38
[#39]: https://github.com/FregataOrg/ocudu-ue/issues/39
[#40]: https://github.com/FregataOrg/ocudu-ue/issues/40
[#41]: https://github.com/FregataOrg/ocudu-ue/issues/41
[#42]: https://github.com/FregataOrg/ocudu-ue/issues/42
[#43]: https://github.com/FregataOrg/ocudu-ue/issues/43
[#44]: https://github.com/FregataOrg/ocudu-ue/issues/44
[#45]: https://github.com/FregataOrg/ocudu-ue/issues/45
[#46]: https://github.com/FregataOrg/ocudu-ue/issues/46
[#47]: https://github.com/FregataOrg/ocudu-ue/issues/47
[#48]: https://github.com/FregataOrg/ocudu-ue/issues/48
[#49]: https://github.com/FregataOrg/ocudu-ue/issues/49
[#50]: https://github.com/FregataOrg/ocudu-ue/issues/50
[#51]: https://github.com/FregataOrg/ocudu-ue/issues/51
[#52]: https://github.com/FregataOrg/ocudu-ue/issues/52
[#53]: https://github.com/FregataOrg/ocudu-ue/issues/53
[#55]: https://github.com/FregataOrg/ocudu-ue/issues/55
[#64]: https://github.com/FregataOrg/ocudu-ue/issues/64
[#92]: https://github.com/FregataOrg/ocudu-ue/issues/92
[#110]: https://github.com/FregataOrg/ocudu-ue/issues/110
[#112]: https://github.com/FregataOrg/ocudu-ue/issues/112
[#115]: https://github.com/FregataOrg/ocudu-ue/issues/115
[#117]: https://github.com/FregataOrg/ocudu-ue/issues/117
