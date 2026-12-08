# ADR 0003: UE executor and threading model

- Status: accepted
- Date: 2026-12-07
- Issue: #37

## Context

UE MAC builds the UL transport block within the slot budget. It needs the result of
`rlc_tx_lower_layer_interface::pull_pdu()` synchronously. OCUDU RLC already splits lower-side TX state from upper-side
TX and RX state using `pcell_executor` and `ue_executor`. RX PDU handling, RX timer callbacks and `rlc_entity::stop()`
need the same serialization domain. DU-high achieves this with priority lanes of one `priority_task_strand`.

Phase 0 loopback and stress tests used manual workers on one thread to verify protocol behavior. The shared executor
boundaries also need tests that run on real threads.

## Decision

### Executors and ownership (Q1 and Q2)

[`ue_executor_mapper`](../../../include/ocudu/ue/stack/ue_executor_mapper.h) exposes these executor roles.

| Role          | Work                                                                                    |
| ------------- | --------------------------------------------------------------------------------------- |
| `rt`          | Slot indications, MAC DL demux, UL mux and `pull_pdu()`, HARQ, RA timing, RLC lower TX. |
| `ctrl`        | RRC, NAS, bearer management, timers, RLC upper control and SRB RLC upper/PDCP.          |
| `ul_data`     | DRB PDCP TX and RLC upper TX data.                                                      |
| `dl_data`     | DRB RLC RX and PDCP RX.                                                                 |
| `crypto`      | DRB PDCP security workers. The UE PDCP factory defaults `max_nof_crypto_workers` to 1.  |
| `io`          | TUN reads and writes.                                                                   |
| `rlc_cleanup` | Serialized, non-RT PDU recycling. A single UE may use `ctrl` for this role.             |

`ctrl`, `ul_data` and `dl_data` are lanes of one UE strand, in descending priority order. The whole strand is the RLC
upper-side serialization domain. Pass the `ctrl` lane to `ue_rlc_entity_creation_message::ctrl_executor` for RLC's
`ue_executor` and `rt` for its `pcell_executor`. MAC defers SRB `byte_buffer_slice` PDUs to RLC RX on `ctrl` and DRB
PDUs to RLC RX on `dl_data`. SRB TX and both SRB PDCP directions run on `ctrl`. RLC timers and bearer stop remain
serialized with both data lanes. Direct calls within an owning context include MAC's `pull_pdu()` and the RLC/PDCP data
interfaces when the two layers share a lane. SDAP runs UL on `ul_data` and DL on `dl_data`.

The table gives initial queue defaults for the production mapper in #82, in pending tasks per queue. The mapper
allocates the queues before starting the slot path. Handoffs use bounded enqueueing via `defer`. Shared RLC and PDCP
also call `execute` on some edges. Those edges enqueue across execution domains and may run inline within the owning
domain.

| Handoff                                  | Destination   | Default | Policy at capacity                          |
| ---------------------------------------- | ------------- | ------- | ------------------------------------------- |
| L1 → `rt`                                | `rt`          | 256     | Count slot overruns and reception failures. |
| `ctrl` → `rt`, RLC upper → lower         | `rt`          | Shared  | Reject new config or retry changes.         |
| L1 control indications → `ctrl`          | `ctrl`        | 256     | Keep and retry a sync-status report.        |
| `rt` → `ctrl`, data lanes → `ctrl`       | `ctrl`        | Shared  | Retry lifecycle work asynchronously.        |
| MAC SRB RX                               | `ctrl`        | Shared  | Count an unadmitted PDU as dropped.         |
| MAC DRB RX                               | `dl_data`     | 1024    | Count an unadmitted PDU as dropped.         |
| `io` → `ul_data`                         | `ul_data`     | 1024    | Count an unadmitted SDU as dropped.         |
| Data lanes → `crypto` → originating lane | `crypto`      | 1024    | Reject excess work and guarantee return.    |
| `dl_data` → `io`                         | `io`          | 1024    | Count an unadmitted output SDU as dropped.  |
| RLC lower → `rlc_cleanup`                | `rlc_cleanup` | 256     | Retain buffers on rejected flush.           |

The destination queues are bounded lock-free MPMC queues. Crypto returns use the corresponding UE data lanes. When
`rlc_cleanup` aliases `ctrl`, it shares that lane's capacity. The recycler itself uses a bounded SPSC buffer bin. RLC's
own upper-to-lower SDU queue remains bounded lock-free SPSC, with RLC's configured capacity and discard rules.

- L1 sends cell search results, MIB, sync status and RRM measurements to `ctrl`. Never drop a sync-status report
  silently, because a missing report affects RRC's N310/N311 counting. The sender keeps a report that `ctrl` did not
  admit and retries it in order.
- A lost slot indication is an overrun. The next indication accounts for elapsed time, so MAC cannot rely on having seen
  the slot of a result it receives. Rejecting a PDSCH result or UL grant at `rt` admission counts as a reception
  failure. Release any associated buffer in an RT-safe way. MAC RX handoffs likewise use RT-safe buffer ownership on
  success and rejection.
- Keep pending completions and timer ticks for retry. Never silently drop lifecycle work. A new configuration whose
  admission fails can be rejected before application.

The production mapper in #82 must guarantee space for the strand dequeue task. The in-tree strand can discard queued
work when its backing executor rejects that task. The mapper must also reserve admission for mandatory slot, control and
stop work where producers share a destination, and reserve return capacity for admitted crypto work so the strand can
release the final token. The RT path never waits for queue space, takes a mutex or invokes an allocating log path.

The stack supplies an explicit `pdu_recycler` backed by `rlc_cleanup_executor()`. Size each recycler bin for its single
RT producer, its admitted RLC window and queued discards. Provide drain opportunities and keep the bin alive through the
last cleanup. The UE RLC factory's inline fallback frees buffers on `rt`, and the shared recycler also frees inline if
its bin overflows. The stack budget must keep the bin below that fallback. Also budget for `pull_pdu()`, processing RLC
STATUS PDUs and expiry of `t-PollRetransmit` on `rt` (TS 38.322 §5.3.3.3 and §5.3.3.4). `pull_pdu()` is mutex-free and
already marked `OCUDU_RTSAN_NONBLOCKING`. Issue #64 covers MAC, HARQ, UL mux and virtual L1 calls, and owns the
slot-path annotation of `ue_slot_timer`.

### Slot clock and timers (Q3)

Under #36 Q11, L1 marshals RT indications onto `rt` and `on_slot_indication` names the current slot. L1 applies k0/k1/k2
and provides absolute `slot_point`s. MAC uses the L1 TX lead-time and DL result-delay bounds.

From the moment the stack starts the L1 clock, L1 issues an indication for every slot of its local slot clock. This
continues before synchronisation, during cell search, radio-link-failure recovery and handover, so RRC timers such as
T311 and T304 and NAS timers keep running. Before synchronisation, L1 numbers slots locally. Phase 1 uses one continuous
clock shared with the gNB at a fixed numerology, so its slot numbering has no discontinuity.

The stack's L1 notifier fan-out calls
[`ue_slot_timer::on_slot_indication`](../../../include/ocudu/ue/stack/ue_slot_timer.h) on `rt` and also forwards the
slot to MAC. This is the stack's single source of ticks for `timer_manager`. The clock counts each 1 ms subframe
boundary crossed since the last indication, including skipped slots. It uses elapsed slot distance and the previous
slot's position in the subframe. For example, at 30 kHz, slot 1 → slot 3 crosses one boundary. The arithmetic handles
SFN wrap for successive indications less than half an SFN cycle apart at a fixed numerology. To count from the first
indication, initialize the epoch to the preceding slot. Defer batches of ticks to `ctrl` and carry rejected counts into
the next attempt, as in the DU-high clock controller. `timer_manager::tick()` can allocate when growing its timer or
deferred expiry deques. Run ticks in one serialized context (the `ctrl` lane). The current `timer_manager` API requires
calls to `tick()` on one worker, so the mapper must preserve that affinity.

When L1 re-times at first synchronisation, a change of serving cell or a numerology change, slot numbering is
discontinuous. The stack calls `ue_slot_timer::reset_epoch()` on `rt` before processing indications in that epoch, with
the slot preceding the first indication of the new epoch as the reference. Queued and pending ticks are kept. The old
sub-millisecond remainder is dropped, introducing less than 1 ms of error per re-epoch.

**Open point.** The UE stack and L1 interface maintainers own the discontinuity signal. Decide the new L1 notifier
method before #92 and before Phase 2b synchronisation work. The extension leaves existing callers unchanged. The same
decision covers MAC: an absolute slot deadline has no meaning across a renumbering. For the procedures in scope, a
discontinuity either precedes any MAC deadline (first synchronisation) or coincides with a MAC reset (reconfiguration
with sync and re-establishment, TS 38.331 §5.3.5.5.2 and §5.3.7.2). A later numerology change without a reset, such as a
BWP switch, needs its own rule.

Use each upper-side `unique_timer` only from the UE strand and bind its expiry to the `ctrl` lane. The manager defers
expiry to the timer's bound executor and retries rejected expiry submissions on later ticks. RLC RX owns `t-Reassembly`
and `t-StatusProhibit` on `ctrl`, and RLC lower owns `t-PollRetransmit` on `rt`. For an RT-bound timer, `ctrl` posts
start/stop work to `rt`. `timer_manager` serves RLC, PDCP, RRC and NAS. With 1 ms ticks, a timer configured for D ms
reaches logical expiry after roughly D−1 to D ms from the start, before any executor dispatch delay.

MAC stores deadlines as absolute `slot_point`s and checks whether the current slot has reached or passed each deadline
in `on_slot_indication` on `rt`. A lost indication therefore cannot stretch the deadline. These deadlines include
`ra-ResponseWindow` (`sl1` is 0.5 ms at 30 kHz), `ra-ContentionResolutionTimer`, `timeAlignmentTimer`,
`sr-ProhibitTimer`, the BSR timers and HARQ RTT deadlines. Preserve the procedure's reference slot and any specified
symbol offset when deriving a deadline. Judge DL reception windows by the L1 reception slot and allow for the configured
DL result delay before declaring expiry.

### Reconfiguration, AS security and lifetime (Q4)

Prepare changes to MAC logical-channel tables and RLC lower state on `ctrl`. Post the prepared change to `rt`, then post
completion and hand any replaced state back to `ctrl` for reclamation. Use an `async_task<void>` that suspends or a
completion callback so both executors keep running while the operation is pending.

Two L1 operations do not use this handoff. RRC passes an L1 configuration snapshot to L1 on `ctrl`, and L1 publishes it
at one of its own slot boundaries (#36). How the stack learns that a snapshot became active is an open point of the
L1/L2 interface. MAC issues RNTI monitoring changes to L1 directly on `rt` with the first slot they apply to, so they
take effect by the first relevant PDCCH occasion.

For SRBs, run AS security activation synchronously on `ctrl` with inline crypto. #57 implements verification of
`SecurityModeCommand`. On success, enable integrity and RX deciphering, submit `SecurityModeComplete` to PDCP with TX
ciphering disabled, then enable TX ciphering before admitting the next SRB PDU. On failure, retain the prior security
state and send `SecurityModeFailure`. The in-tree PDCP RX submits crypto during `handle_pdu()` and both directions clear
and rebuild their engine pools without a lock in `configure_security()`. Keep SRB crypto and its PDCP continuations on
the inline control path. The priority strand's `execute()` always enqueues, so passing the lane as a PDCP return
executor can let a queued SRB RX PDU reach crypto before the security transition. Gate entry on `ctrl` and use inline
executors for those continuations. Bind timers to the `ctrl` lane. The transition requires no `rt` hop.

For DRB re-keying, close admission to PDCP on the UE strand before calling `notify_pdu_processing_stopped()` on TX and
RX. That call adjusts token accounting. The admission gate prevents the data lanes from creating more tokens while the
control task is suspended. Await both `tx_crypto_awaitable()` and `rx_crypto_awaitable()`, configure both directions,
then call `restart_pdu_processing()` and reopen admission. The underlying `manual_event_flag` resumes on the thread that
sets it. Release the last token on the UE strand so the security transition resumes there.

For bearer teardown, complete these steps in order.

1. Remove the logical channel from MAC on `rt` and close bearer ingress from adjacent layers. Guard queued work on
   `ul_data` and `dl_data` so it cannot reach the retired bearer after a higher-priority stop task overtakes it.
2. Stop RLC and PDCP on the UE strand. RLC AM's `stop()` posts the lower-side timer stop to `rt`. PDCP `stop()` closes
   its token epoch, so teardown awaits the tokens without separately calling `notify_pdu_processing_stopped()`.
3. Await both directions' crypto tokens on the UE strand.
4. Complete one more `rt` round trip after the lower-side stop, ordered behind its work on `rt`. This drains tasks
   holding `this`, including RLC TX AM STATUS handling and MAC buffer-state updates. Account for their return
   notifications and complete any outstanding recycler work before releasing the associated state.
5. Destroy the bearer on `ctrl` after all of these completions.

### Verification and integration (Q5 and Q6)

The manual mapper borrows the `rt_worker` and `ctrl_worker` from `ue_deterministic_test`, preserving their timer factory
bindings. It runs the UE strand on `ctrl_worker` and registers extra workers with `add_worker()`. The fixture calls
`stop_workers()` before derived teardown. Standalone tests verify priority routing, asynchronous reconfiguration, and 15
kHz and 30 kHz clock accounting with skipped, repeated and backward indications, SFN wrap, enqueue rejection, epoch
changes and deferred ticks that outlive the clock.

The real-thread mapper runs one worker for `rt`, one for the UE strand, one for `crypto` and one for `io`. Tests
labelled `tsan` verify RT-to-strand dispatch and slot-driven ticks, then exercise RLC AM RX, reassembly expiry and stop
requests with RX and slot indications in flight. The RLC test checks the expiry-generated STATUS report, ordered and
intact at-most-once delivery for the chosen input, closed ingress after `stop()` and completion of queued work before
shutdown. These tests run under ASan in PR CI and under the nightly `ue-tsan` preset.

Issue #45 integrates the mapper and clock with `ue_virtual_slot_test` and drives the fixture through the normal slot
path. #46 wires the MAC RT and RLC boundaries. Layer factories take one `task_executor&` per role. The stack uses the
mapper to supply those dependencies. #54 owns the bearer lifetime contract and #57 the SRB security transition. The
inline SRB crypto in #57 needs no drain. Real-thread PDCP crypto-drain tests belong to #59 for DRB teardown and to #96
for DRB re-keying. #65 uses the shared slot clock for the virtual L1 integration test.

## Alternatives considered

- **Blocking dispatch-and-wait.** Waiting for `rt` deadlocks on a single-threaded manual fixture and risks priority
  inversion on real threads.
- **`tick()` inline on `rt`.** The timer manager can allocate on a tick and exceeds the allowed RT work.
- **Ticking only when `subframe_slot_index() == 0`.** The slot stream can skip that indication and lose a millisecond.
- **Separate unsynchronised `ctrl`, `ul_data` and `dl_data` executors.** RLC RX, timer callbacks and stop share mutable
  state and can race across those executors.
- **A strand per bearer.** Bearer-local strands would require extra handoffs for cross-bearer control operations and a
  separate scheduling rule to prioritize SRBs over DRBs.
- **SPSC rings for executor handoffs.** Several destinations have multiple producers. A ring per producer would add
  arbitration and separate wake-up logic to the existing executor interface.
- **`unique_timer` for MAC deadlines.** Millisecond granularity cannot represent single-slot windows at 30 kHz, and a
  deferred expiry introduces queue delay on top of the radio deadline.

## Consequences

- RLC keeps its existing two serialization domains and MAC can build UL PDUs synchronously within the slot path.
- Upper-side concurrency comes from offloading crypto and TUN I/O. The three UE lanes serialize bearer state while
  controlling which queued work runs first.
- #37 proves the mapper and clock standalone. #45 supplies integration evidence once its dependencies land.
- #82 builds the production mapper with the strand backing executor, admission guarantees and recycler capacity
  described here.

## Spec interpretation notes

- TS 38.211 §4.3.1, §4.3.2 and Table 4.3.2-1 give one slot per subframe at 15 kHz and two at 30 kHz. Counting crossed
  subframe boundaries preserves elapsed radio time when an indication is skipped. Clock continuity and re-epoching are
  stack design rules that let RRC and NAS timers advance across serving-cell changes and outages.
- TS 38.331 §5.3.5.5.2 starts T304 during reconfiguration with sync, and §5.3.7.2 and §5.3.7.3 cover T311 across RLF
  recovery and cell selection. TS 24.501 §10.2 lists the 5GMM timers. None of these procedures can rely on indications
  from a continuously available serving cell.
- TS 38.321 §5.1.4, §5.1.5, §5.2, §5.4.4, §5.4.5 and §5.7 place radio deadlines in MAC procedures. TS 38.331 §6.3.2
  (`RACH-ConfigGeneric`) expresses `ra-ResponseWindow` in slots. A millisecond queue tick cannot track a single 30 kHz
  slot.
- TS 38.322 §5.2.3.2 and §5.3.3 tie receive and poll timers to their respective RLC state. In AM, a sequence-number gap
  starts `t-Reassembly` even when later complete SDUs can be delivered. Expiry advances the reporting boundary and
  triggers a STATUS report for the missing data (§5.2.3.2.4 and §5.3.4).
- TS 38.331 §5.3.4.3 and TS 33.501 §6.7.4 require command verification before RX deciphering and integrity protection of
  the unciphered `SecurityModeComplete`. The UE enables TX ciphering after that message. Serializing the transition with
  SRB PDCP on `ctrl` preserves the security state seen by the first subsequent ciphered message.

## References consulted

- The [#37 decision and approval thread](https://github.com/FregataOrg/ocudu-ue/issues/37) and the review of PR #201.
- The [#36 design](https://github.com/FregataOrg/ocudu-ue/issues/36) through the companion PR #200 design note
  `docs/ue/design/l1-l2-interface.md`.
- Context from [#11](https://github.com/FregataOrg/ocudu-ue/issues/11),
  [#22](https://github.com/FregataOrg/ocudu-ue/issues/22) and [#14](https://github.com/FregataOrg/ocudu-ue/issues/14),
  recorded in the #37 thread.
- The pinned TS 38.211, TS 38.321, TS 38.322, TS 38.331, TS 24.501 and TS 33.501 text extracts in `ocudu-ue-specs` at
  `90d6483`. See the [specification baseline](../spec-baseline.md).
