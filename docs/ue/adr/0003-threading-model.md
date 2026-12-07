# ADR 0003: UE executor and threading model

- Status: proposed
- Date: 2026-12-07
- Issue: #37

## Context

UE MAC builds the UL transport block within the slot budget. It needs the result of
`rlc_tx_lower_layer_interface::pull_pdu()` synchronously. OCUDU RLC already splits lower-side TX state from upper-side
TX and RX state using `pcell_executor` and `ue_executor`. RX PDU handling, RX timer callbacks and `rlc_entity::stop()`
need the same serialization domain. DU-high achieves this with priority lanes of one `priority_task_strand`.

Phase 0 loopback and stress tests ran on manual workers on one thread. They verified protocol behavior and provided no
evidence of synchronization across real threads.

## Decision

### Executors and ownership (Q1 and Q2)

[`ue_executor_mapper`](../../../include/ocudu/ue/stack/ue_executor_mapper.h) exposes these executor roles.

| Role          | Work                                                                                                                                                                                  |
| ------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `rt`          | Slot indications, MAC DL demux, MAC UL mux and synchronous `pull_pdu()`, HARQ, RA timing and RLC lower-side TX (`pcell_executor`).                                                    |
| `ctrl`        | RRC, NAS, bearer management, RLC upper-side control and timers, PDCP timers and SRB PDCP processing. Maps to `ue_rlc_entity_creation_message::ctrl_executor` for RLC's `ue_executor`. |
| `ul_data`     | DRB PDCP TX and RLC upper-side TX data.                                                                                                                                               |
| `dl_data`     | RLC RX PDU processing and DRB PDCP RX.                                                                                                                                                |
| `crypto`      | DRB PDCP security workers. The UE PDCP factory defaults `max_nof_crypto_workers` to 1.                                                                                                |
| `io`          | TUN reads and writes.                                                                                                                                                                 |
| `rlc_cleanup` | Serialized, non-RT PDU recycling. A single UE may use `ctrl` for this role.                                                                                                           |

`ctrl`, `ul_data` and `dl_data` are lanes of one UE strand, in descending priority order. The whole strand is the RLC
upper-side serialization domain. Use the `ctrl` lane handle where RLC accepts a single `ue_executor`. MAC defers
`byte_buffer_slice` PDUs to RLC RX on `dl_data`. For an SRB, deliver the resulting SDU from RLC to PDCP on `ctrl` and
admit SRB TX on `ctrl` too. RLC timers and bearer stop remain serialized with both data lanes. Direct calls within an
owning context include MAC's `pull_pdu()` and the RLC/PDCP data interfaces when the two layers share a lane.

Phase 1a uses the following initial queue capacities. They are implementation defaults in units of pending tasks per
queue and can be tuned when the production stack is wired. Allocate the queues before starting the slot path. All task
handoffs between the roles use bounded enqueueing via `defer`. Shared RLC and PDCP also call `execute` on some edges.
Back those edges with enqueueing across execution domains and permit inline execution only within the owning domain.

| Handoff                                             | Destination queue                                                                                                 | Behaviour at capacity                                                                                                                                                                                                            |
| --------------------------------------------------- | ----------------------------------------------------------------------------------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| L1 → `rt`, `ctrl` → `rt`, RLC upper → lower         | `rt`, lock-free MPMC, 256                                                                                         | Keep mandatory slot/control/stop work admissible. Reject a new config before applying it, or asynchronously retry pending state changes. A lost slot indication is an overrun and the next indication accounts for elapsed time. |
| `rt` → `ctrl`, data lanes → `ctrl`                  | `ctrl` lane, lock-free MPMC, 256                                                                                  | Retain pending completion and timer-tick state and retry asynchronously. Never silently drop lifecycle work.                                                                                                                     |
| `io` → `ul_data`                                    | `ul_data` lane, lock-free MPMC, 1024                                                                              | Drop an unadmitted SDU and account for it.                                                                                                                                                                                       |
| `rt` → `dl_data`                                    | `dl_data` lane, lock-free MPMC, 1024                                                                              | Drop an unadmitted DL PDU and account for it. Use RT-safe buffer ownership on both success and rejection.                                                                                                                        |
| `ul_data` / `dl_data` → `crypto` → originating lane | `crypto`, lock-free MPMC, 1024. Return queues are the corresponding UE strand lanes.                              | Reject unadmitted DRB work. Reserve return capacity for admitted crypto work so the final token can be released on the UE strand.                                                                                                |
| `dl_data` → `io`                                    | `io`, lock-free MPMC, 1024                                                                                        | Drop an unadmitted output SDU and account for it.                                                                                                                                                                                |
| RLC lower → `rlc_cleanup`                           | Serialized lock-free MPMC, 256, or the `ctrl` lane if shared. The recycler itself uses a bounded SPSC buffer bin. | Retain buffers in the bin on a failed flush submission. Provide enough bin capacity and drain opportunities for the admitted RLC window and queued discards.                                                                     |

Give the UE strand a backing executor with guaranteed space for its dequeue task. The in-tree strand discards queued
work if it cannot schedule that task, so a lane enqueue alone cannot guarantee delivery on a saturated shared backing
executor. Reserve admission for mandatory work where data and control producers share a destination. The RT path never
waits for queue space, takes a mutex or invokes an allocating log path. RLC's own upper-to-lower SDU queue remains a
bounded lock-free SPSC queue with RLC's configured capacity and discard rules.

The stack supplies an explicit `pdu_recycler` backed by `rlc_cleanup_executor()`. Size each recycler bin for its
single RT producer and keep it alive through the last cleanup. The UE RLC factory's inline fallback frees buffers on
`rt`, and the shared recycler also frees inline if its bin overflows. The stack budget must cover the backlog so the
bin stays below that fallback. Also budget for `pull_pdu()`, processing incoming RLC STATUS PDUs, and expiry of
`t-PollRetransmit` on `rt` (TS 38.322 §5.3.3.3 and §5.3.3.4). `pull_pdu()` is mutex-free and already marked
`OCUDU_RTSAN_NONBLOCKING`. Issue #64 annotates the UE stack's allocation-free RT entry points and checks the full path.

### Slot clock and timers (Q3)

Under #36 Q11, L1 marshals RT indications onto `rt` and `on_slot_indication` names the current air-interface slot.
L1 applies k0/k1/k2 and provides absolute `slot_point`s. MAC uses the L1 TX lead-time and DL result-delay bounds.
The serving cell's slot clock drives one `timer_manager`, with a tick per 1 ms subframe. TS 38.211 §4.3.1 and
Table 4.3.2-1 give one slot per subframe at 15 kHz and two at 30 kHz.

`rt` counts subframe boundaries crossed since the last slot indication, including boundaries in skipped slots.
[`ue_slot_timer`](../../../include/ocudu/ue/stack/ue_slot_timer.h) starts from a slot epoch and uses the elapsed slot
distance plus the previous position within the subframe. For example, 30 kHz slot 1 → slot 3 crosses one boundary.
This also works across SFN wrap for successive indications within half an SFN cycle at a fixed numerology. Set a new
epoch when restarting the slot clock or changing numerology. To count from the first indication, initialize the
epoch to the preceding slot. Defer a batch of ticks to `ctrl` and carry rejected tick counts into the next attempt,
as in the DU-high clock controller. `timer_manager::tick()` can allocate when growing its timer or deferred-expiry
deques. Run it on the same control thread throughout the manager's lifetime.

Use each `unique_timer` from one owning thread. The manager defers expiry to the timer's bound executor and retries
rejected expiry submissions on later ticks. RLC RX owns `t-Reassembly` and `t-StatusProhibit` on the UE strand, and
RLC lower owns `t-PollRetransmit` on `rt`. For an RT-bound timer, `ctrl` posts start/stop work to `rt`.
`timer_manager` serves RLC, PDCP, RRC and NAS. With 1 ms ticks a timer configured for D ms reaches logical expiry after
roughly D−1 to D ms from the start, before any executor dispatch delay.

MAC owns slot counters on `rt` and compares deadlines in `on_slot_indication`. These include `ra-ResponseWindow`
(`sl1` is 0.5 ms at 30 kHz), `ra-ContentionResolutionTimer`, `timeAlignmentTimer`, `sr-ProhibitTimer`, the BSR timers
and HARQ RTT deadlines. Preserve the procedure's reference slot and any specified symbol offset when deriving a
deadline. Judge DL reception windows by the L1 reception slot and allow for the configured DL result delay before
declaring expiry.

### Reconfiguration, AS security and lifetime (Q4)

Prepare changes to MAC logical-channel tables and RLC lower state on `ctrl`. Post the prepared change to `rt` and post
completion back to `ctrl`. Use an `async_task<void>` that suspends or a completion callback. Both lanes must keep
running while the operation is pending. A blocking dispatch-and-wait would deadlock on the manual fixture's one thread
and creates priority inversion on real threads.

For SRBs, run AS security activation synchronously on `ctrl` with inline crypto. Verify `SecurityModeCommand` using
the hook in #57. On success, enable integrity, submit `SecurityModeComplete` to PDCP while TX ciphering is disabled,
then enable ciphering before admitting the next SRB PDU. On failure, retain the prior security state and send
`SecurityModeFailure`. The in-tree PDCP RX submits crypto during `handle_pdu()` and both directions clear and rebuild
their engine pools without a lock in `configure_security()`. Keep SRB crypto and its PDCP continuations on the inline
control path. The priority strand's `execute()` always enqueues, so passing the lane as a PDCP return executor can let
a queued SRB RX PDU reach crypto before the security transition. Gate entry on `ctrl` and use inline executors for those
continuations. Bind timers to the real control lane. The transition requires no `rt` hop.

For DRB re-keying, close admission to PDCP on the UE strand before calling `notify_pdu_processing_stopped()` on TX and
RX. That call adjusts token accounting. The admission gate prevents the data lanes from creating more tokens while
the control task is suspended. Await both `tx_crypto_awaitable()` and `rx_crypto_awaitable()`, configure both directions,
then call `restart_pdu_processing()` and reopen admission. The underlying `manual_event_flag` resumes on the thread
that sets it. Reserve the crypto return dispatches so token release and the security transition stay on the UE strand.

For bearer teardown, complete these steps in order.

1. Remove the logical channel from MAC on `rt` and close bearer ingress from adjacent layers. Guard queued work on
   `ul_data` and `dl_data` so it cannot reach the retired bearer after a higher-priority stop task overtakes it.
2. Stop RLC and PDCP on the UE strand. RLC AM's `stop()` posts the lower-side timer stop to `rt`. PDCP `stop()`
   closes its token epoch, so teardown awaits the tokens without separately calling `notify_pdu_processing_stopped()`.
3. Await both directions' crypto tokens on the UE strand.
4. Complete one more `rt` round trip after the lower-side stop, ordered behind its work on `rt`. This drains tasks
   holding `this`, including RLC TX AM STATUS handling and MAC buffer-state updates. Account for their return
   notifications and complete any outstanding recycler work before releasing the associated state.
5. Destroy the bearer on `ctrl` after all of these completions.

### Verification and integration (Q5 and Q6)

The manual mapper borrows the `rt_worker` and `ctrl_worker` from `ue_deterministic_test`, preserving their timer
factory bindings. It runs the UE strand on `ctrl_worker` and registers extra workers with `add_worker()`. The fixture
calls `stop_workers()` before derived teardown. Standalone tests verify routing, asynchronous reconfiguration, and
15 kHz and 30 kHz tick accounting with skipped slots and enqueue rejection. A `tsan`-labelled test uses real workers
and the three UE strand lanes for cross-thread synchronization in the nightly `ue-tsan` preset.

#45 integrates the mapper and clock with `ue_virtual_slot_test`. It advances by slots, catches up elapsed subframes
on `ctrl` and drives the fixture through the normal slot path. #46 wires the MAC RT and RLC boundaries. #54 owns the
bearer lifetime contract, #57 the SRB security transition and #59 bearer reconfiguration. These bearer integrations
must add real-thread tests for RLC RX PDU handling concurrent with timer expiry and stop requests, and for PDCP crypto
drain during re-keying and teardown. #64 verifies the RT safety budget and #65 uses the shared slot clock for the
virtual L1 integration test.

## Consequences

- RLC keeps its existing two serialization domains and MAC can build UL PDUs synchronously within the slot path.
- Upper-side concurrency comes from offloading crypto and TUN I/O. The three UE lanes serialize bearer state while
  controlling which queued work runs first.
- #37 proves the mapper and clock standalone. #45 supplies integration evidence once its dependencies land.
- The production stack supplies the strand backing executor, admission guarantees and recycler capacity described
  here when it wires the shared OCUDU primitives.

## Spec interpretation notes

- TS 38.211 §4.3.1 and Table 4.3.2-1 define the slot-to-subframe relationship. Counting crossed subframe boundaries
  preserves the elapsed radio time when an indication is skipped.
- TS 38.321 §5.1.4, §5.1.5, §5.2, §5.4.4, §5.4.5 and §5.7 place radio deadlines in MAC procedures. TS 38.331
  §6.3.2 (`RACH-ConfigGeneric`) expresses `ra-ResponseWindow` in slots. A millisecond queue tick cannot track a
  single 30 kHz slot. TS 38.322 §5.2.3.2 and §5.3.3 put receive and poll timers with the respective RLC state.
- TS 38.331 §5.3.4.3 and TS 33.501 §6.7.4 require the UE to verify the command and protect `SecurityModeComplete`
  with integrity while leaving that message unciphered. Serializing the transition with SRB PDCP on `ctrl` preserves
  the security state seen by the first subsequent ciphered message.

## References consulted

- Design and approval threads [#37](https://github.com/FregataOrg/ocudu-ue/issues/37) and
  [#36](https://github.com/FregataOrg/ocudu-ue/issues/36).
- Context [#11](https://github.com/FregataOrg/ocudu-ue/issues/11), [#22](https://github.com/FregataOrg/ocudu-ue/issues/22)
  and [#14](https://github.com/FregataOrg/ocudu-ue/issues/14).
- Follow-ups [#45](https://github.com/FregataOrg/ocudu-ue/issues/45), [#46](https://github.com/FregataOrg/ocudu-ue/issues/46),
  [#54](https://github.com/FregataOrg/ocudu-ue/issues/54), [#57](https://github.com/FregataOrg/ocudu-ue/issues/57),
  [#59](https://github.com/FregataOrg/ocudu-ue/issues/59), [#64](https://github.com/FregataOrg/ocudu-ue/issues/64)
  and [#65](https://github.com/FregataOrg/ocudu-ue/issues/65).
- The [pinned specification revisions](../spec-baseline.md) in `ocudu-ue-specs` at `90d6483`.
