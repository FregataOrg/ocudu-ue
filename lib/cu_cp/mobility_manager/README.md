# Mobility Manager

The Mobility Manager decides whether and where to hand over a UE. It resolves the target and builds the request. It does
not run the handover itself. Instead it schedules a task on the task scheduler of the UE, and the task awaits the layer
that runs the procedure:

- For an intra-CU handover, the task awaits `on_intra_cu_handover_required()`, and `cu_cp_impl` runs
  `intra_cu_handover_routine`.
- For an inter-CU handover over Xn, the task awaits the XnAP handover preparation.
- For an inter-CU handover over NG, the task awaits the NGAP handover preparation.
- For a Conditional Handover (CHO), the task awaits `on_intra_cu_cho_required()`, and `cu_cp_impl` runs
  `conditional_handover_coordinator_routine`.

To make the decision, it uses `cell_meas_manager` for the neighbor topology and the CHO candidates,
`du_processor_repository` for the local cells and their CGIs, `xnap_repository` to find the Xn peer of a target gNB-ID,
`ngap_repository` for the AMF of the UE, and `ue_manager` for the UE contexts. It owns the
`mobility_manager_metrics_aggregator`, in which the mobility routines count the handover events. It also implements
`cu_cp_mobility_command_handler`, so that an external caller such as O&M or E2 can start `trigger_handover()` and
`trigger_conditional_handover()` through `cu_cp_impl`.

The public contract is the `mobility_manager` class (`mobility_manager_impl.h`) and `cu_cp_mobility_command_handler`
(`include/ocudu/cu_cp/cu_cp_command_handler.h`). The [CU-CP](../README.md) main README has the end-to-end sequences with
the DU, AMF and peer-gNB signalling.

---

## Procedures

| Procedure                         | File                                                                                                                                                                                                                                | 3GPP reference                                      |
| --------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------- |
| Handover Decision                 | `mobility_manager_impl.cpp`                                                                                                                                                                                                         | -                                                   |
| Intra-gNB (Inter-DU) Handover     | `routines/mobility/intra_cu_handover_routine.cpp`                                                                                                                                                                                   | TS 38.401 section 8.2.1.1                           |
| Inter-gNB Handover (NGAP)         | `lib/ngap/procedures/ngap_handover_preparation_procedure.cpp`, `routines/mobility/inter_cu_handover_source_routine.cpp`                                                                                                             | TS 38.413 section 8.4.1                             |
| Inter-gNB Handover (XnAP)         | `lib/xnap/procedures/xnap_source_handover_preparation_procedure.cpp`, `routines/mobility/inter_cu_handover_source_routine.cpp`                                                                                                      | TS 38.423 section 8.2.1                             |
| Conditional Handover Preparation  | `routines/mobility/conditional_handover_coordinator_routine.cpp`, `conditional_handover_reconfiguration_routine.cpp`                                                                                                                | TS 38.331 section 5.3.5.13                          |
| Conditional Handover Execution    | `routines/mobility/conditional_handover_target_routine.cpp`, `conditional_handover_source_routine.cpp`, `inter_cu_conditional_handover_target_execution_routine.cpp`, `inter_cu_conditional_handover_source_completion_routine.cpp` | TS 38.331 section 5.3.5.13, TS 38.423 section 8.2.8 |
| Conditional Handover Cancellation | `routines/mobility/conditional_handover_cancellation_routine.cpp`                                                                                                                                                                   | TS 38.331 section 5.3.5.13                          |

### Handover Decision

A handover starts from a Cell Measurement Manager report that a neighbor is better than the serving cell, or from
`trigger_handover()`. The Mobility Manager uses the report only when `trigger_handover_from_measurements` is set. This
flag is off by default. The manager ignores the request when the UE cannot be reconfigured, for example during another
handover. It rejects a target cell that the CU-CP serves but keeps administratively deactivated. An inter-CU handover
needs the TAC of the target cell. When a handover goes ahead, the manager disables new reconfigurations of the UE,
except for the handover command.

```mermaid
sequenceDiagram
    box CU-CP
        participant CellMeas as Cell Meas Manager
        participant MobMgr as Mobility Manager
        participant DUP as DU Processor
        participant CUCPP as CU-CP
        participant XnAP
        participant NGAP
    end

    CellMeas->>MobMgr: on_neighbor_better_than_spcell()
    Note over MobMgr: Check the trigger flag and the UE state
    alt Target cell served by a local DU
        MobMgr->>DUP: get_cgi(neighbor_pci)
        MobMgr->>CUCPP: on_intra_cu_handover_required()
        Note over CUCPP: Run intra_cu_handover_routine
    else Xn peer for the target gNB-ID
        MobMgr->>XnAP: handle_handover_request_required()
        Note over XnAP: Run the XnAP handover preparation
    else No Xn peer
        MobMgr->>NGAP: handle_handover_preparation_request()
        Note over NGAP: Run the NGAP handover preparation through the AMF
    end
```

### Intra-gNB (Inter-DU) Handover

The handover moves a UE between two cells of the same CU-CP (TS 38.401 section 8.2.1.1). The source and target cells can
be on the same DU or on different DUs. The Mobility Manager resolves the CGI of the target cell at the target DU.
`intra_cu_handover_routine` then sets up the UE context at the target DU and sends the `RRCReconfiguration` through the
source DU.

### Inter-gNB Handover

The handover moves a UE to a cell of another gNB. If an Xn peer exists for the target gNB-ID, the Mobility Manager
builds an XnAP Handover Request (TS 38.423 section 8.2.1). The request carries the security context with `K_NG-RAN*` for
the target cell (TS 33.501 section 6.9.2.3.2), the PDU sessions, the RRC handover preparation information and the
location reporting request of the UE. The manager derives `K_NG-RAN*` on a copy, so the key of the UE stays the same.
The derivation needs the PCI and SSB ARFCN of the target cell from the Cell Measurement Manager. Without an Xn peer, the
manager builds an NGAP Handover Preparation request, which reaches the target through the AMF (TS 38.413 section 8.4.1).
When the Handover Command arrives, `cu_cp_impl` runs `inter_cu_handover_source_routine`.

### Conditional Handover Preparation

A CHO starts from `trigger_conditional_handover()` or, when `trigger_cho_on_ue_setup` is set, automatically. The
automatic CHO starts after the first PDU Session Resource Setup that creates a DRB, and again after a CHO completes at
the target. The UE must support CHO. Without a candidate list, the candidates are all neighbors of the serving cell. The
manager accepts at most 8 unique candidate PCIs. It resolves each candidate PCI:

- A PCI of a local DU cell gives an intra-CU candidate.
- Another PCI gives an inter-CU candidate when the Cell Measurement Manager knows the cell, an Xn peer serves its
  gNB-ID, and the SSB ARFCN of the cell is known.

`conditional_handover_coordinator_routine` prepares all candidates in parallel, over F1AP or over Xn. Then
`conditional_handover_reconfiguration_routine` sends the `RRCReconfiguration` with the conditional reconfiguration (TS
38.331 section 5.3.5.13) to the UE. The coordinator starts the CHO execution timer with the requested timeout.

### Conditional Handover Execution

The UE executes the CHO towards one candidate. For an intra-CU candidate, the target DU sends Access Success. The source
UE then runs `conditional_handover_source_routine`, which cancels the other candidates. On the target UE,
`conditional_handover_target_routine` waits for the `RRCReconfigurationComplete` and moves the UE contexts to the
target. For an inter-CU candidate, the target CU-CP sends XnAP Handover Success (TS 38.423 section 8.2.8). The source
then runs `inter_cu_conditional_handover_source_completion_routine`, and the target runs
`inter_cu_conditional_handover_target_execution_routine`.

### Conditional Handover Cancellation

When the CHO execution timer expires before the UE executes the CHO, `cu_cp_impl` runs
`conditional_handover_cancellation_routine`. The routine sends an `RRCReconfiguration` that removes the conditional
reconfiguration from the UE and clears the CHO context of the source UE.
