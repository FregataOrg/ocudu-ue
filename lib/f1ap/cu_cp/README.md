# F1AP (CU-CP side)

The F1AP CU-CP layer implements the F1-C interface between the CU-CP and each connected DU (TS 38.473). The CU-CP
creates one `f1ap_cu_impl` for each connected DU and deletes it when it removes the DU. Each instance has its own
message notifier, UE context list and DU-wide transaction manager.

The F1AP layer runs all received PDUs on the CU-CP control executor. A UE-associated response completes the event of its
UE, which the gNB-CU UE F1AP ID identifies. A non-UE-associated response completes the DU-wide transaction that its
Transaction ID identifies. The F1AP layer sends a UL RRC message to the UE bearer handler of its SRB.

The F1AP layer gets each gNB-CU UE F1AP ID from one `gnb_cu_ue_f1ap_id_allocator`. All DUs share this allocator, so the
ID is unique in the gNB-CU (TS 38.401 section 6.2.1). The DU allocates the gNB-DU UE F1AP ID.

The public interface is `include/ocudu/f1ap/cu_cp/f1ap_cu.h`. The F1AP layer notifies the DU Processor of DU and UE
events through `f1ap_du_processor_notifier`.

---

## Procedures

### Association Management

Procedures that set up, update and remove the F1 interface between a DU and the CU-CP.

| Procedure                   | File                                        | 3GPP reference          |
| --------------------------- | ------------------------------------------- | ----------------------- |
| F1 Setup                    | `f1_setup_procedure.cpp`                    | TS 38.473 section 8.2.3 |
| gNB-DU Configuration Update | `du_config_update_procedure.cpp`            | TS 38.473 section 8.2.4 |
| gNB-CU Configuration Update | `gnb_cu_configuration_update_procedure.cpp` | TS 38.473 section 8.2.5 |
| F1 Removal                  | `f1_removal_procedure.cpp`                  | TS 38.473 section 8.2.8 |

#### F1 Setup

Handles the first F1AP message of a new DU (TS 38.473 section 8.2.3). The F1AP layer handles the request in one
synchronous call, without a coroutine. It rejects a request without a gNB-DU name, without served cells, with an invalid
NR CGI or without gNB-DU System Information. The DU Processor leaves out the cells that the CU-CP cannot serve. It does
not activate a cell that is admin-locked or that has no connected AMF for its PLMNs.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DU->>F1AP: F1SetupRequest
    Note over F1AP: Check the DU name and the served cells
    alt Request is valid
        F1AP->>DUP: on_new_du_setup_request()
        Note over DUP: Store the DU configuration, select the cells to activate
        alt DU accepted
            F1AP->>DU: F1SetupResponse (Cells to be Activated)
        else DU rejected
            F1AP->>DU: F1SetupFailure
        end
    else Request is invalid
        F1AP->>DU: F1SetupFailure
    end
```

#### gNB-DU Configuration Update

Handles a configuration change of a connected DU (TS 38.473 section 8.2.4), e.g. served cells that the DU adds, modifies
or deletes. The F1AP layer leaves out a cell that it cannot decode. The DU Processor applies the update to the DU
configuration and selects the cells to activate or deactivate.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DU->>F1AP: GNBDUConfigurationUpdate
    Note over F1AP: Decode the cells to add, modify and delete
    F1AP->>DUP: on_new_du_config_update()
    Note over DUP: Update the DU configuration
    alt Update accepted
        F1AP->>DU: GNBDUConfigurationUpdateAcknowledge (cells to activate or deactivate)
    else Update rejected
        F1AP->>DU: GNBDUConfigurationUpdateFailure
    end
```

#### gNB-CU Configuration Update

Sends a configuration change from the CU-CP to a connected DU (TS 38.473 section 8.2.5). The update can activate,
deactivate or bar cells. It can also carry the gNB-CU name. The DU Processor starts the procedure.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DUP->>F1AP: handle_gnb_cu_configuration_update()
    F1AP->>DU: GNBCUConfigurationUpdate
    Note over DU: Apply the cell changes
    alt DU accepts
        DU->>F1AP: GNBCUConfigurationUpdateAcknowledge
        F1AP-->>DUP: success
    else DU rejects
        DU->>F1AP: GNBCUConfigurationUpdateFailure
        F1AP-->>DUP: failure with cause
    else Timeout
        F1AP-->>DUP: failure
    end
```

#### F1 Removal

Handles a request of the DU to remove the F1 interface (TS 38.473 section 8.2.8). The F1AP layer discards a request
without a Transaction ID (TS 38.473 section 10). The procedure cancels the running transactions of each UE of the DU. It
also marks each UE, so that a later UE Context Release sends no F1AP message. The CU-CP then resets these UEs. After
that, the procedure sends the response.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DU->>F1AP: F1RemovalRequest
    opt The DU has UEs
        Note over F1AP: Cancel the UE transactions, mark the UEs
        F1AP->>DUP: on_transaction_info_loss()
        Note over DUP: The CU-CP resets the UEs
    end
    F1AP->>DU: F1RemovalResponse
```

### UE Context Management

Procedures that create, modify and release the UE contexts in the DU.

| Procedure                  | File                                                     | 3GPP reference          |
| -------------------------- | -------------------------------------------------------- | ----------------------- |
| UE Context Setup           | `ue_context_setup_procedure.cpp`                         | TS 38.473 section 8.3.1 |
| UE Context Release Request | `f1ap_cu_impl.cpp` (`handle_ue_context_release_request`) | TS 38.473 section 8.3.2 |
| UE Context Release         | `ue_context_release_procedure.cpp`                       | TS 38.473 section 8.3.3 |
| UE Context Modification    | `ue_context_modification_procedure.cpp`                  | TS 38.473 section 8.3.4 |
| Access Success             | `f1ap_cu_impl.cpp` (`handle_access_success`)             | TS 38.473 section 8.3.8 |

#### UE Context Setup

Creates a UE context in the DU (TS 38.473 section 8.3.1). The CU-CP uses it in the Initial Context Setup, in a handover
to a target cell and in an RRC Resume. If the UE has no F1AP UE context, the procedure creates one with a new gNB-CU UE
F1AP ID. Otherwise, it uses the existing context. If the response carries a C-RNTI, the DU Processor creates the UE RRC
context, unless the SRBs of the UE are already active. On failure, the procedure deletes the F1AP UE context only if it
created that context.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor
    participant CUCP as CU-CP

    CUCP->>F1AP: handle_ue_context_setup_request()
    Note over F1AP: Find or create the F1AP UE context
    F1AP->>DU: UEContextSetupRequest
    Note over DU: Set up the UE resources
    alt Success
        DU->>F1AP: UEContextSetupResponse
        Note over F1AP: Store the gNB-DU UE F1AP ID
        opt C-RNTI present and SRBs not active
            F1AP->>DUP: on_ue_rrc_context_creation_request()
            Note over DUP: Create the UE RRC context, connect the SRB adapters
        end
        F1AP-->>CUCP: success
    else Failure
        DU->>F1AP: UEContextSetupFailure
        Note over F1AP: Delete the F1AP UE context if this procedure created it
        F1AP-->>CUCP: failure with cause
    else Timeout
        Note over F1AP: Delete the F1AP UE context if this procedure created it
        F1AP-->>CUCP: failure
    end
```

#### UE Context Release Request

Handles a request of the DU to release a UE (TS 38.473 section 8.3.2). The F1AP layer ignores the request if a UE
Context Release of this UE has already started. The DU Processor cancels all RRC transactions of the UE. It then asks
the CU-CP to release the UE.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DU->>F1AP: UEContextReleaseRequest
    alt UE Context Release already started
        Note over F1AP: Ignore the request
    else
        F1AP->>DUP: on_du_initiated_ue_context_release_request()
        Note over DUP: Cancel the RRC transactions, ask the CU-CP to release the UE
    end
```

#### UE Context Release

Releases the UE context in the DU (TS 38.473 section 8.3.3). The command can carry a last RRC message, e.g. RRCRelease,
on a given SRB. The procedure returns the UE index on success. It returns an invalid UE index on timeout or
cancellation, or when the gNB-DU UE F1AP ID of the response is not the ID of the command. The procedure keeps the F1AP
UE context. The CU-CP deletes it later through `remove_ue_context()`.

Only one release runs for each UE. A second call waits for the running release, or gets the stored result of a completed
release. During an F1 Removal, the procedure sends no command and returns the UE index at once.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant CUCP as CU-CP

    CUCP->>F1AP: handle_ue_context_release_command()
    alt F1 Removal in progress
        F1AP-->>CUCP: UE index
    else Release already started
        Note over F1AP: Wait for the running release or use the stored result
        F1AP-->>CUCP: result of that release
    else
        F1AP->>DU: UEContextReleaseCommand
        Note over DU: Release the UE resources
        alt Complete with matching gNB-DU UE F1AP ID
            DU->>F1AP: UEContextReleaseComplete
            F1AP-->>CUCP: UE index
        else Timeout or ID mismatch
            F1AP-->>CUCP: invalid UE index
        end
    end
```

#### UE Context Modification

Modifies an existing UE context in the DU, e.g. to add or release DRBs (TS 38.473 section 8.3.4). The procedure returns
a failure with a cause when the DU rejects the request or the timeout expires.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant CUCP as CU-CP

    CUCP->>F1AP: handle_ue_context_modification_request()
    F1AP->>DU: UEContextModificationRequest
    Note over DU: Modify the bearer and radio configuration
    alt Success
        DU->>F1AP: UEContextModificationResponse
        F1AP-->>CUCP: success
    else Failure
        DU->>F1AP: UEContextModificationFailure
        F1AP-->>CUCP: failure with cause
    else Timeout
        F1AP-->>CUCP: failure
    end
```

#### Access Success

Handles the report of the DU that a UE accessed a cell during a Conditional Handover (TS 38.473 section 8.3.8). The DU
Processor finds the source UE of the Conditional Handover. It then starts the CHO source routine on the scheduler of the
source UE. This routine cancels the other candidates and clears the CHO context of the source UE. For an inter-CU
Conditional Handover, the source UE is in another CU-CP, so the DU Processor ignores the report.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    DU->>F1AP: AccessSuccess (NR CGI)
    Note over F1AP: Find the UE, decode the NR CGI
    F1AP->>DUP: on_access_success()
    Note over DUP: Find the source UE, start the CHO source routine
```

### RRC Message Transfer

Procedures that carry RRC messages between the UE and the CU-CP over F1-C.

| Procedure                       | File                                                  | 3GPP reference          |
| ------------------------------- | ----------------------------------------------------- | ----------------------- |
| Initial UL RRC Message Transfer | `f1ap_cu_impl.cpp` (`handle_initial_ul_rrc_message`)  | TS 38.473 section 8.4.1 |
| DL RRC Message Transfer         | `f1ap_cu_impl.cpp` (`handle_dl_rrc_message_transfer`) | TS 38.473 section 8.4.2 |
| UL RRC Message Transfer         | `f1ap_cu_impl.cpp` (`handle_ul_rrc_message`)          | TS 38.473 section 8.4.3 |

#### Initial UL RRC Message Transfer

Handles the first UL-CCCH message of a UE (TS 38.473 section 8.4.1). The F1AP layer drops the message if the NR CGI or
the C-RNTI is not valid. It allocates a gNB-CU UE F1AP ID and gets a new UE index from the DU Processor. It then asks
the DU Processor to create the UE RRC context and the SRB adapters. Last, it sends the RRC container to the RRC UE on
SRB0. See the RRC Setup, RRC Reestablishment and RRC Resume flows in the [CU-CP](../../cu_cp/README.md) main README for
the next steps.

If the DU-to-CU RRC Container is not present, the DU cannot serve the UE (TS 38.473 section 8.4.1.2). The F1AP layer
then creates the UE with an empty container, and the RRC UE rejects the UE.

For an RRC Resume, the DU Processor can return the UE index of an existing UE. The F1AP layer then stores the new gNB-DU
UE F1AP ID in the existing F1AP UE context. The higher layers release the new UE index.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor
    participant RRC as RRC UE

    DU->>F1AP: InitialULRRCMessageTransfer
    Note over F1AP: Check the NR CGI and the C-RNTI, allocate the gNB-CU UE F1AP ID
    F1AP->>DUP: request_new_ue_creation()
    Note over DUP: Allocate a UE index
    F1AP->>DUP: on_ue_rrc_context_creation_request()
    Note over DUP: Create the PDCP and RRC contexts, connect the SRB adapters
    alt Existing UE (RRC Resume)
        Note over F1AP: Store the new gNB-DU UE F1AP ID in the existing context
    else New UE
        Note over F1AP: Store the SRB notifiers
    end
    F1AP->>RRC: on_ul_ccch_pdu()
    Note over RRC: Handle RRCSetupRequest, RRCReestablishmentRequest or RRCResumeRequest
```

#### DL RRC Message Transfer

Sends an RRC message to the UE through the DU (TS 38.473 section 8.4.2). On SRB1 and SRB2, the RRC container holds a PDU
of the SRB PDCP entity. The SRB PDCP entity applies ciphering and integrity protection when AS security is active.

In an RRC Reestablishment on the same DU, the CU-CP moves the old UE to the new UE index through
`handle_ue_id_update()`. The next DLRRCMessageTransfer of the UE then carries the Old gNB-DU UE F1AP ID (TS 38.401
section 8.7). The DU uses this ID to find the old UE context.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant RRC as RRC UE

    RRC->>F1AP: handle_dl_rrc_message_transfer()
    Note over F1AP: Add the UE F1AP IDs, the SRB ID and the Old gNB-DU UE F1AP ID if pending
    F1AP->>DU: DLRRCMessageTransfer
    Note over DU: Send the RRC message to the UE
```

#### UL RRC Message Transfer

Handles a UL-DCCH message of a UE (TS 38.473 section 8.4.3). The F1AP layer drops a message on SRB0 or on an SRB that is
not active. SRB1 and SRB2 PDUs go to the [SRB PDCP](../../cu_cp/pdcp/README.md) entity for deciphering and integrity
verification. The SRB PDCP entity then sends the RRC message to the RRC UE.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant PDCP as SRB PDCP
    participant RRC as RRC UE

    DU->>F1AP: ULRRCMessageTransfer
    F1AP->>PDCP: on_ul_dcch_pdu()
    Note over PDCP: Decipher and verify integrity
    PDCP->>RRC: handle_ul_dcch_pdu()
    Note over RRC: Handle the RRC message
```

### Paging Procedures

| Procedure | File                                 | 3GPP reference          |
| --------- | ------------------------------------ | ----------------------- |
| Paging    | `f1ap_cu_impl.cpp` (`handle_paging`) | TS 38.473 section 8.7.1 |

#### Paging

Asks the DU to page a UE on the cells that the CU-CP selected (TS 38.473 section 8.7.1). The CU-CP selects the cells of
each DU before it calls the F1AP layer. See [NGAP](../../ngap/README.md) for the core network side of the flow.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant CUCP as CU-CP

    CUCP->>F1AP: handle_paging()
    F1AP->>DU: Paging
    Note over DU: Page the UE on the recommended cells
```

### Reference Time Procedures

Procedures that get the reference time of the DU. The CU-CP uses it to relate its own clock to the radio frame timing of
an NTN cell.

| Procedure                                    | File                                                    | 3GPP reference           |
| -------------------------------------------- | ------------------------------------------------------- | ------------------------ |
| Reference Time Information Reporting Control | `f1ap_cu_impl.cpp` (`handle_ref_time_info_report_ctrl`) | TS 38.473 section 8.12.1 |
| Reference Time Information Report            | `f1ap_cu_impl.cpp` (`handle_ref_time_info_report`)      | TS 38.473 section 8.12.2 |

#### Reference Time Information Reporting

Asks the DU for reference time information, on demand or periodically (TS 38.473 section 8.12.1). The F1AP layer sends
the request once, right after it accepts the F1 Setup, when the CU-CP configuration enables it. Each report pairs a
reference time with its SFN (TS 38.473 section 8.12.2).

The DU Processor stores the report for each served cell of the DU in `cu_cp_ntn_ref_time_store`
(`include/ocudu/cu_cp/cu_cp_ntn_ref_time_store.h`). The NTN configuration manager reads the latest mapping from its
timer context to time its periodic NTN configuration updates. The set of tracked cells does not change after the store
is created. A lock-free buffer for each cell carries the latest mapping between the CU-CP execution context and the NTN
timer context.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant DUP as DU Processor

    Note over F1AP: F1 Setup accepted, reference time reporting enabled
    F1AP->>DU: ReferenceTimeInformationReportingControl (on demand or periodic)
    loop While reporting is active
        DU->>F1AP: ReferenceTimeInformationReport
        Note over F1AP: Pair the reference time with its SFN
        F1AP->>DUP: on_ref_time_info_report()
        Note over DUP: Store the mapping for the served cells of the DU
    end
```

### Positioning

Procedures that exchange positioning information between the CU-CP and the DU for the NRPPa layer. See
[NRPPa](../../nrppa/README.md) for the end-to-end positioning flow.

| Procedure                        | File                                                  | 3GPP reference            |
| -------------------------------- | ----------------------------------------------------- | ------------------------- |
| TRP Information Exchange         | `f1ap_trp_information_exchange_procedure.cpp`         | TS 38.473 section 8.13.8  |
| Positioning Information Exchange | `f1ap_positioning_information_exchange_procedure.cpp` | TS 38.473 section 8.13.9  |
| Positioning Measurement          | `f1ap_positioning_measurement_procedure.cpp`          | TS 38.473 section 8.13.3  |
| Positioning Activation           | `f1ap_positioning_activation_procedure.cpp`           | TS 38.473 section 8.13.10 |
| E-CID Measurement Initiation     | `f1ap_e_cid_measurement_initiation_procedure.cpp`     | TS 38.473 section 8.13.12 |

#### TRP Information Exchange

Gets the Transmission/Reception Point (TRP) information of the DU (TS 38.473 section 8.13.8). NRPPa asks the CU-CP for
the TRP information. The CU-CP runs this procedure on each DU in turn and collects the responses. This procedure is
non-UE-associated.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant CUCP as CU-CP

    loop Each DU
        CUCP->>F1AP: handle_trp_information_request()
        F1AP->>DU: TRPInformationRequest
        Note over DU: Collect the TRP information
        alt Success
            DU->>F1AP: TRPInformationResponse
            F1AP-->>CUCP: TRP information
        else Failure or timeout
            F1AP-->>CUCP: failure
        end
    end
```

#### Positioning Information Exchange

Gets the SRS configuration of a UE and other positioning information from the serving DU of the UE (TS 38.473 section
8.13.9).

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant NRPPa

    NRPPa->>F1AP: handle_positioning_information_request()
    F1AP->>DU: PositioningInformationRequest
    Note over DU: Collect the SRS configuration of the UE
    alt Success
        DU->>F1AP: PositioningInformationResponse
        F1AP-->>NRPPa: positioning information
    else Failure or timeout
        F1AP-->>NRPPa: failure
    end
```

#### Positioning Measurement

Asks the DU to measure the SRS of a target UE (TS 38.473 section 8.13.3). The DU reports UL RTOA, UL SRS-RSRP and UL AoA
results for each TRP. This procedure is non-UE-associated, so it uses a Transaction ID.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant NRPPa

    NRPPa->>F1AP: handle_positioning_measurement_request()
    F1AP->>DU: PositioningMeasurementRequest
    Note over DU: Measure UL RTOA, UL SRS-RSRP and UL AoA
    alt Success
        DU->>F1AP: PositioningMeasurementResponse
        F1AP-->>NRPPa: measurement results
    else Failure or timeout
        F1AP-->>NRPPa: failure
    end
```

#### Positioning Activation

Starts a semi-persistent or aperiodic SRS transmission of a UE in the DU (TS 38.473 section 8.13.10). The procedure
returns a failure without a request to the DU when mandatory fields are missing.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant NRPPa

    NRPPa->>F1AP: handle_positioning_activation_request()
    F1AP->>DU: PositioningActivationRequest
    Note over DU: Configure and start the SRS transmission
    alt Success
        DU->>F1AP: PositioningActivationResponse
        F1AP-->>NRPPa: success
    else Failure or timeout
        F1AP-->>NRPPa: failure
    end
```

#### E-CID Measurement Initiation

Asks the serving DU of a UE for E-CID measurements, on demand or periodically (TS 38.473 section 8.13.12). The request
carries the LMF and RAN UE Measurement IDs and the measurement quantities, e.g. NR Angle of Arrival. The procedure
returns a failure without a request to the DU when F1AP cannot encode the requested periodicity.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant NRPPa

    NRPPa->>F1AP: handle_e_cid_measurement_request()
    F1AP->>DU: ECIDMeasurementInitiationRequest
    Note over DU: Start the E-CID measurement
    alt Success
        DU->>F1AP: ECIDMeasurementInitiationResponse
        F1AP-->>NRPPa: measurement result
    else Failure
        DU->>F1AP: ECIDMeasurementInitiationFailure
        F1AP-->>NRPPa: failure with cause
    else Timeout
        F1AP-->>NRPPa: failure
    end
```

### Public Warning System

| Procedure             | File                                  | 3GPP reference          |
| --------------------- | ------------------------------------- | ----------------------- |
| Write-Replace Warning | `write_replace_warning_procedure.cpp` | TS 38.473 section 8.5.1 |

#### Write-Replace Warning

Asks a DU to broadcast an ETWS (SIB6 and SIB7) or CMAS (SIB8) warning message on the given cells (TS 38.473 section
8.5.1). The CU-CP sends one request for each SIB type. See the [CU-CP](../../cu_cp/README.md) main README for the
end-to-end flow to all DUs.

```mermaid
sequenceDiagram
    participant DU
    participant F1AP as F1AP (CU)
    participant CUCP as CU-CP

    CUCP->>F1AP: handle_write_replace_warning_request()
    F1AP->>DU: WriteReplaceWarningRequest
    Note over DU: Broadcast the SIB6, SIB7 or SIB8 warning message
    alt Success
        DU->>F1AP: WriteReplaceWarningResponse
        F1AP-->>CUCP: success (cells with completed broadcast)
    else Timeout
        F1AP-->>CUCP: failure
    end
```

### Lifecycle Management

| Procedure | File                      | 3GPP reference |
| --------- | ------------------------- | -------------- |
| F1AP Stop | `f1ap_stop_procedure.cpp` | n/a            |

#### F1AP Stop

Runs when the CU-CP removes a DU, e.g. after the F1-C connection closes or when the CU-CP stops. No 3GPP procedure
matches it. The procedure cancels all UE transactions and reports the affected UEs to the CU-CP. It then stops the
DU-wide transactions of the gNB-CU Configuration Update, Write-Replace Warning, TRP Information Exchange and Positioning
Measurement. A running procedure of these types then returns a failure. A procedure that starts after the stop returns a
failure and sends no request to the DU.
