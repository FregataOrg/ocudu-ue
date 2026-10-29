# UP Resource Manager

The UP Resource Manager holds the user-plane state of one UE (`up_context`): the PDU sessions, their DRBs and the QoS
flows of each DRB. Each `cu_cp_ue_impl` has one instance. The PDU session routines use it in three steps. First,
`validate_request()` checks an NGAP request against the current state. Second, `calculate_update()` computes the
`up_config_update`, which lists the PDU sessions and DRBs that E1AP (CU-UP) and F1AP (DU) must add, modify or remove.
Third, `apply_config_update()` stores the result after the routine succeeds.

The manager maps each QoS flow to its own DRB. The NG-RAN node decides this mapping (TS 38.300 section 12.1). The first
DRB of the UE is the default DRB. The 5QI of the flow selects the PDCP, SDAP and RLC configuration from the
`five_qi_config` of the CU-CP. A UE has at most `max_nof_drbs_per_ue` DRBs.

- DRB ID allocation: the manager takes the lowest DRB ID that no DRB uses and that the UE has not used with the current
  K_gNB. A handover target prefers the DRB ID that the source used for the same QoS flow, if this ID is free.
- DRB ID refresh: when the free DRB IDs run out, `key_refresh_required()` or `key_refresh_useful()` returns true. The
  PDU session routine then starts an intra-cell handover, which changes K_gNB. A handover target starts with a new UP
  context. After an RRC Reestablishment, `refresh_drb_id_after_key_change()` frees the DRB IDs that no DRB uses.
- Validation: a setup request is rejected when it is empty, when it uses an existing PDU session ID, or when a QoS flow
  has a 5QI without configuration. A modify request is rejected when it is empty, names an unknown PDU session or QoS
  flow, has a 5QI without configuration, or removes all QoS flows of a session. A release command is rejected when it is
  empty or names an unknown PDU session.
- Modification: a new QoS flow gets a new DRB. A removed QoS flow releases its DRB. A release removes all DRBs of the
  PDU session.

The public contract is the `up_resource_manager` class (`up_resource_manager_impl.h`). It has no separate public header
under `include/ocudu/cu_cp/`. The PDU session routines in `lib/cu_cp/routines/` include it directly.

---

## PDU Session Resource Setup Flow

The PDU Session Resource Setup routine (TS 38.413 section 8.2.1) calls the UP Resource Manager before and after the
E1AP, F1AP and RRC steps. The routine sets up a bearer context at the CU-UP for the first PDU session, and modifies the
existing bearer context for the next ones. On a failure, the routine marks all requested PDU sessions as failed and does
not store the update.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant Routine as PDU Session Setup Routine
        participant UPRM as UP Resource Manager
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    AMF->>NGAP: PDUSessionResourceSetupRequest
    NGAP->>Routine: Start the routine
    Routine->>UPRM: validate_request()
    Note over UPRM: Check the PDU session IDs and the 5QIs
    Routine->>UPRM: calculate_update()
    Note over UPRM: Allocate DRB IDs, map QoS flows to DRBs
    Routine->>CUUP: BearerContextSetupRequest or BearerContextModificationRequest
    CUUP->>Routine: Response with the NG-U and F1-U endpoints
    Routine->>DU: UEContextModificationRequest (DRBs to set up)
    DU->>Routine: UEContextModificationResponse
    Routine->>CUUP: BearerContextModificationRequest (DU F1-U endpoints)
    CUUP->>Routine: BearerContextModificationResponse
    Routine->>UE: RRCReconfiguration (through the DU)
    UE->>Routine: RRCReconfigurationComplete
    Routine->>UPRM: apply_config_update()
    Note over UPRM: Store the PDU sessions and DRBs
    Routine->>NGAP: Setup result
    NGAP->>AMF: PDUSessionResourceSetupResponse
```
