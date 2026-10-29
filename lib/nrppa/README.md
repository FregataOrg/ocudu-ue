# NRPPa

The NRPPa layer implements the NR Positioning Protocol A between the CU-CP and the Location Management Function (LMF)
(TS 38.455). NRPPa has no interface of its own. NGAP carries the NRPPa PDUs over N2 in the NRPPa transport messages (TS
38.413 section 8.10). A UE-associated transport gives NRPPa the UE index, and a non-UE-associated transport gives NRPPa
the AMF index. NRPPa sends each answer back with the same index through `nrppa_cu_cp_notifier`. E-CID, Positioning
Information and Positioning Activation requests must arrive in a UE-associated transport. TRP Information and
Measurement requests must arrive in a non-UE-associated transport. NRPPa drops a request that arrives in the other
transport type.

NRPPa answers a request from the UE context in the CU-CP, from the DUs, or from both. It reaches a DU through the F1AP
notifier in `du_ctxt_list[du_index].f1ap`. The CU-CP registers each DU with `handle_du_addition()` and removes it with
`handle_du_removal()`. A request to all DUs goes through `nrppa_cu_cp_notifier`, because only the CU-CP can reach all
DUs. NRPPa keeps an NRPPa UE context for each UE with an E-CID measurement. When the CU-CP moves a UE to a new UE index
at an intra-CU-CP RRC Reestablishment or handover, `update_ue_index()` moves the NRPPa UE context to the new index.

The public contract is expressed through `include/ocudu/nrppa/nrppa.h`.

---

## Procedures

The layer supports two positioning methods. **E-CID** locates a UE from its serving cell. NRPPa reports the serving cell
identity and its TAC, and the SS-RSRP, SS-RSRQ, CSI-RSRP and CSI-RSRQ results that the UE reported over RRC. For an
on-demand request, NRPPa also gets the NR Angle of Arrival from the DU. **TRP-based** positioning has the DUs measure
the uplink SRS of the UE: angle of arrival, relative time of arrival, gNB Rx-Tx time difference and SRS-RSRP. Before the
LMF requests these measurements, it must know where the TRPs are and how the SRS of the UE is configured. The SRS must
also be active. The first two groups below prepare and run these measurements. The third group is E-CID.

### Configuration Exchange

Procedures that give the LMF the information it needs before it requests measurements: the TRP locations and the SRS
configuration of the UE.

| Procedure                        | File                                             | 3GPP reference          |
| -------------------------------- | ------------------------------------------------ | ----------------------- |
| Positioning Information Exchange | `positioning_information_exchange_procedure.cpp` | TS 38.455 section 8.2.6 |
| TRP Information Exchange         | `trp_information_exchange_procedure.cpp`         | TS 38.455 section 8.2.8 |

#### Positioning Information Exchange

Gets the SRS configuration and other positioning information of a UE from its serving DU (TS 38.455 section 8.2.6).
NRPPa sends a PositioningInformationFailure when the UE does not exist, when the DU of the UE is not connected, or when
the DU rejects the request.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant NRPPa
    end
    participant LMF

    LMF->>NRPPa: Positioning Information Request
    Note over NRPPa: Find the UE and its DU
    NRPPa->>F1AP: Positioning Information Request
    F1AP->>DU: F1AP PositioningInformationRequest
    Note over DU: Collect the SRS configuration of the UE
    alt DU accepts
        DU->>F1AP: F1AP PositioningInformationResponse
        F1AP->>NRPPa: Positioning Information Response
        NRPPa->>LMF: Positioning Information Response
    else DU rejects
        DU->>F1AP: F1AP PositioningInformationFailure
        F1AP->>NRPPa: Positioning Information Failure
        NRPPa->>LMF: Positioning Information Failure
    end
```

#### TRP Information Exchange

Gets the Transmission/Reception Point (TRP) information of all connected DUs (TS 38.455 section 8.2.8). NRPPa forwards
each request to the CU-CP with `on_trp_information_request()`. The CU-CP asks each connected DU in turn and collects the
answers. NRPPa records which DU hosts each reported TRP ID in the TRP registry (`nrppa_trp_registry`). NRPPa does not
store the TRP information itself, so each request goes to the DUs. The Measurement procedure uses the registry to send
the request for each TRP to the correct DU. `handle_du_removal()` removes the TRPs of a DU from the registry. When no DU
answers, NRPPa sends a TRPInformationFailure.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant NRPPa
    end
    participant LMF

    LMF->>NRPPa: TRP Information Request
    NRPPa->>CUCPP: on_trp_information_request()
    loop For each connected DU
        CUCPP->>F1AP: TRP Information Request
        F1AP->>DU: F1AP TRPInformationRequest
        Note over DU: Return the TRP geometry and capabilities
        DU->>F1AP: F1AP TRPInformationResponse
        F1AP->>CUCPP: TRP Information Response
    end
    CUCPP->>NRPPa: TRP information of all DUs
    alt At least one DU answered
        Note over NRPPa: Record the DU of each TRP ID
        NRPPa->>LMF: TRP Information Response
    else No DU answered
        NRPPa->>LMF: TRP Information Failure
    end
```

### Measurement Activation and Reporting

Procedures that start the uplink reference signal transmission of the UE and collect the resulting measurements.

| Procedure              | File                                   | 3GPP reference          |
| ---------------------- | -------------------------------------- | ----------------------- |
| Positioning Activation | `positioning_activation_procedure.cpp` | TS 38.455 section 8.2.9 |
| Measurement            | `measurement_procedure.cpp`            | TS 38.455 section 8.5.1 |

#### Positioning Activation

Activates the semi-persistent or aperiodic SRS transmission of a UE at its serving DU (TS 38.455 section 8.2.9). NRPPa
sends a PositioningActivationFailure when the UE does not exist, when the DU of the UE is not connected, or when the DU
rejects the request.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant NRPPa
    end
    participant LMF

    LMF->>NRPPa: Positioning Activation Request
    Note over NRPPa: Find the UE and its DU
    NRPPa->>F1AP: Positioning Activation Request
    F1AP->>DU: F1AP PositioningActivationRequest
    Note over DU: Activate the SRS transmission
    alt DU accepts
        DU->>F1AP: F1AP PositioningActivationResponse
        F1AP->>NRPPa: Positioning Activation Response
        NRPPa->>LMF: Positioning Activation Response
        Note over UE: Start to send the SRS
    else DU rejects
        DU->>F1AP: F1AP PositioningActivationFailure
        F1AP->>NRPPa: Positioning Activation Failure
        NRPPa->>LMF: Positioning Activation Failure
    end
```

#### Measurement

Gets TRP measurements of the UE SRS from the DUs (TS 38.455 section 8.5.1). NRPPa allocates a RAN Measurement ID and
creates a measurement context. The context links the answers of the DUs to the request. NRPPa finds the DU of each
requested TRP in the TRP registry and groups the TRPs for each DU. It sends one F1AP Positioning Measurement Request to
each DU in turn and collects the results. NRPPa sends the Measurement Response with the results of all DUs that
answered. Then it removes the measurement context.

NRPPa sends a MeasurementFailure in these cases:

- No RAN Measurement ID is free.
- The TRP registry is empty, because no TRP Information Exchange ran before.
- No requested TRP belongs to a connected DU.
- No DU answers with a result.

```mermaid
sequenceDiagram
    participant DU as DU (one for each group of TRPs)
    box CU-CP
        participant F1AP as F1AP (CU)
        participant NRPPa
    end
    participant LMF

    LMF->>NRPPa: Measurement Request
    Note over NRPPa: Allocate the RAN Measurement ID, find the DU of each TRP
    loop For each DU with a requested TRP
        NRPPa->>F1AP: Positioning Measurement Request
        F1AP->>DU: F1AP PositioningMeasurementRequest
        Note over DU: Measure the SRS of the UE
        DU->>F1AP: F1AP PositioningMeasurementResponse
        F1AP->>NRPPa: Positioning Measurement Response
    end
    alt At least one DU answered
        Note over NRPPa: Collect the results of all DUs
        NRPPa->>LMF: Measurement Response
    else No DU answered
        NRPPa->>LMF: Measurement Failure
    end
    Note over NRPPa: Remove the measurement context
```

### E-CID Measurement

Procedures that start, send and stop the E-CID reporting for a UE.

| Procedure                     | File                                                                          | 3GPP reference          |
| ----------------------------- | ----------------------------------------------------------------------------- | ----------------------- |
| E-CID Measurement Initiation  | `e_cid_measurement_initiation_procedure.cpp`                                  | TS 38.455 section 8.2.1 |
| E-CID Measurement Report      | `nrppa_impl.cpp` (`on_meas_report_timer_expired`, `handle_e_cid_meas_result`) | TS 38.455 section 8.2.3 |
| E-CID Measurement Termination | `e_cid_measurement_termination_procedure.cpp`                                 | TS 38.455 section 8.2.4 |

#### E-CID Measurement Initiation

Starts the E-CID measurements for a UE (TS 38.455 section 8.2.1). When the UE has no NRPPa UE context, NRPPa creates one
and allocates a RAN UE Measurement ID. The request asks for on-demand or periodic reporting.

For an on-demand request, NRPPa reads the latest RRC measurement results of the UE with
`on_measurement_results_required()`. When the UE has not reported results yet, NRPPa uses the serving cell of the UE.
When the LMF requests the NR Angle of Arrival, NRPPa also sends an F1AP E-CID Measurement Initiation Request to the DU
of the UE and adds the result of the DU. When the DU gives no result, NRPPa reports the RRC results only. The response
carries the E-CID measurement result.

For a periodic request, NRPPa stores the requested quantities and starts the report timer with the requested
periodicity. The response carries no result. The [E-CID Measurement Report](#e-cid-measurement-report) procedure sends
the results.

NRPPa sends an E-CIDMeasurementInitiationFailure in these cases:

- No RAN UE Measurement ID is free, or the UE does not exist.
- A periodic request arrives while the periodic reporting of the UE runs.
- A periodic request has no Measurement Periodicity IE.
- A periodic request contains no quantity from the RRC measurement results.
- An on-demand request finds no serving cell, or no TAC for the PLMN of the serving cell.
- An on-demand request asks for the NR Angle of Arrival and the DU of the UE is not connected.
- An on-demand request gives no result for any requested quantity.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant NRPPa
    end
    participant LMF

    LMF->>NRPPa: E-CID Measurement Initiation Request
    Note over NRPPa: Create the NRPPa UE context if necessary
    alt On-demand reporting
        NRPPa->>CUCPP: on_measurement_results_required()
        Note over CUCPP: Return the latest RRC results
        opt NR Angle of Arrival requested
            NRPPa->>F1AP: E-CID Measurement Request
            F1AP->>DU: F1AP E-CIDMeasurementInitiationRequest
            Note over DU: Measure the UL Angle of Arrival
            DU->>F1AP: F1AP E-CIDMeasurementInitiationResponse
            F1AP->>NRPPa: E-CID Measurement Result
        end
        NRPPa->>LMF: E-CID Measurement Initiation Response with results
    else Periodic reporting
        Note over NRPPa: Store the quantities, start the report timer
        NRPPa->>LMF: E-CID Measurement Initiation Response
    end
```

#### E-CID Measurement Report

Sends the periodic E-CID results to the LMF (TS 38.455 section 8.2.3). Each time the report timer expires, NRPPa starts
the timer again and reads the latest RRC measurement results of the UE. NRPPa sends an E-CID Measurement Report with the
serving cell, its TAC and the requested quantities. NRPPa sends no report for this period when the UE has no results,
when no TAC is configured for the PLMN, or when no requested quantity has a result.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant NRPPa
    end
    participant LMF

    loop Each time the report timer expires
        NRPPa->>CUCPP: on_measurement_results_required()
        Note over CUCPP: Return the latest RRC results
        NRPPa->>LMF: E-CID Measurement Report
    end
```

#### E-CID Measurement Termination

Stops the periodic E-CID reporting for a UE (TS 38.455 section 8.2.4). The LMF sends an E-CID Measurement Termination
Command. NRPPa stops the report timer and clears the stored quantities and periodicity. The command has no response
message.
