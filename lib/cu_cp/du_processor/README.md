# DU Processor

The DU Processor manages one connected DU. The CU-CP Controller creates one `du_processor_impl` for each F1-C TNL
connection through `du_processor_repository::add_du()`. It removes the processor when the connection closes. The
processor owns the F1AP entity and the RRC DU of the DU, and it keeps the DU configuration records
(`du_configuration_manager`). It handles the F1 Setup and the gNB-DU Configuration Update of the DU. For each UE on the
DU, it builds the RRC UE, the `srb_pdcp_ue_context` with the SRB1 and SRB2 entities ([SRB PDCP](../pdcp/README.md)), and
the adapters between F1AP, SRB PDCP and the RRC UE.

- It answers the cell queries of mobility: `has_cell()`, `get_cgi()` and `get_packed_sib1()`.
- It reports the DU metrics (gNB-DU ID, cells and RRC connection counters) through `get_metrics_handler()`.
- It applies a gNB-CU Configuration Update to the DU configuration records and sends it through F1AP
  (`handle_configuration_update()`).

The public contract is expressed through `du_processor.h` and the `du_processor` interface. Inbound events from F1AP
arrive through `f1ap_du_processor_notifier`. Outbound events towards the CU-CP go through `du_processor_cu_cp_notifier`.
Per-UE SRB PDCP teardown goes through `pdcp_ue_context_removal_handler`.

---

## Procedures

| Procedure                                     | File                    | 3GPP reference                                   |
| --------------------------------------------- | ----------------------- | ------------------------------------------------ |
| F1 Setup                                      | `du_processor_impl.cpp` | TS 38.473 section 8.2.3                          |
| gNB-DU Configuration Update                   | `du_processor_impl.cpp` | TS 38.473 section 8.2.4                          |
| UE RRC Context Creation                       | `du_processor_impl.cpp` | TS 38.473 section 8.4.1, TS 38.473 section 8.3.1 |
| UE Context Release Request (gNB-DU initiated) | `du_processor_impl.cpp` | TS 38.473 section 8.3.2                          |
| Access Success                                | `du_processor_impl.cpp` | TS 38.473 section 8.3.8                          |

### F1 Setup

The DU sends its served cells in the F1 Setup Request (TS 38.473 section 8.2.3). The DU Processor leaves out each cell
whose RRC containers it cannot read or whose configuration the CU-CP cannot serve. It rejects the DU only when no cell
is left. A DU whose PLMNs have no connected AMF is accepted. The CU-CP keeps its cells deactivated until such an AMF
connects. The CU-CP also keeps administratively locked cells deactivated.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant DUP as DU Processor
        participant CUCPP as CU-CP
    end

    DU->>F1AP: F1 Setup Request
    F1AP->>DUP: on_new_du_setup_request()
    Note over DUP: Read cell info and validate the cells
    alt No cell left
        DUP-->>F1AP: rejected
        F1AP->>DU: F1 Setup Failure
    else Cells left
        DUP->>CUCPP: on_connected_plmns_required()
        Note over CUCPP: Return the PLMNs with a connected AMF
        DUP->>CUCPP: on_cell_config_update_request() for each cell
        Note over CUCPP: Update the cell meas config
        DUP->>CUCPP: on_du_cells_reported()
        Note over CUCPP: Create the logical cells<br/>Select the cells to activate
        Note over DUP: Record the other cells as deactivated
        DUP->>CUCPP: on_served_cells_updated()
        DUP-->>F1AP: accepted, cells to activate
        F1AP->>DU: F1 Setup Response (Cells to be Activated List)
    end
```

### gNB-DU Configuration Update

The DU adds, modifies or removes served cells (TS 38.473 section 8.2.4). The DU Processor rejects the update if the DU
is not set up. For each cell that the DU removes, it removes the cell info and releases the UEs of the cell with cause
"cell not available". For each added or modified cell, it updates the cell measurement config. It reports the new cells
to the CU-CP, which selects the cells to activate. The acknowledge carries the Cells to be Activated List and the cells
that the DU still has on air but the CU-CP no longer serves.

### UE RRC Context Creation

F1AP starts this procedure for the first UL-CCCH message of a UE (Initial UL RRC Message Transfer, TS 38.473 section
8.4.1). The UE Context Setup procedure also starts it when the DU allocates a C-RNTI for a UE context, for example for a
handover target cell (TS 38.473 section 8.3.1). For an RRC Resume Request whose I-RNTI matches a local UE, the DU
Processor keeps the existing UE and removes the new UE context. It rejects the resume if the overload of the AMF of the
UE rejects it. On a failure, the DU Processor starts the release of the new UE, which sends an RRCReject.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant DUP as DU Processor
        participant UEM as UE Manager
        participant PDCP as SRB PDCP
        participant RRCDU as RRC DU
    end

    DU->>F1AP: Initial UL RRC Message Transfer
    F1AP->>DUP: request_new_ue_creation()
    DUP->>UEM: add_ue(du_index)
    Note over UEM: Allocate ue_index<br/>Create the task scheduler and cu_cp_ue
    Note over F1AP: Create the F1AP UE context
    F1AP->>DUP: on_ue_rrc_context_creation_request()
    alt RRC Resume of a local UE
        Note over DUP: Reuse the existing UE<br/>Remove the new UE context
    else New UE
        Note over DUP: Check the UE admission limit
        DUP->>UEM: update_ue_context(du_id, pci, c_rnti)
        DUP->>PDCP: Create srb_pdcp_ue_context
        DUP->>RRCDU: add_ue()
        Note over RRCDU: Create rrc_ue_impl
        DUP->>PDCP: connect_rrc_ue()
        Note over DUP: Connect the F1AP to SRB PDCP and F1AP to RRC adapters
    end
    DUP-->>F1AP: ue_index and SRB0/SRB1/SRB2 notifiers
```

### UE Context Release Request (gNB-DU initiated)

The DU asks for the release of a UE (TS 38.473 section 8.3.2). The DU Processor cancels all ongoing RRC transactions of
the UE. Then it asks the CU-CP to release the UE with the F1AP cause converted to an NGAP cause. The CU-CP sends a UE
Context Release Request to the AMF.

### Access Success

During a Conditional Handover, the target DU reports the cell that the UE accessed (TS 38.473 section 8.3.8). For an
intra-CU CHO, the DU Processor finds the source UE through the CHO context of the target UE. It schedules the Access
Success on the task scheduler of the source UE. The CU-CP then runs `conditional_handover_source_routine`, which cancels
the other candidates. For an inter-CU CHO, the source UE is on another CU-CP, and the DU Processor ignores the message.
