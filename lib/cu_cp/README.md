# CU-CP

![image](cu_cp.png)

The CU-CP, or Central Unit - Control Plane, is responsible for the handling of control plane messaging, specifically,
the control plane part of the PDCP protocol. The CU-CP communicates directly with the 5G Core (via the N2 interface),
the CU-UP (via the E1 interface), the DU-high (via the F1-c interface), neighboring gNBs (via the Xn-c interface), the
LMF (via NRPPa), and can also be connected to the near-RT RIC (via the E2 interface). This implementation takes a
UE-centric approach.

[Return to top level architecture diagram](../README.md).

## Components

- **[CU-CP Controller](cu_cp_controller/README.md)**: Controls and monitors all remote node connections (AMF, DU, CU-UP,
  XN-C peer). Admits a new UE only when an AMF and a CU-UP are connected, and selects the AMF of each UE. Drives NG
  Setup on startup and reconnects automatically after N2 link loss.
- **[CU-UP Processor](cu_up_processor/README.md)**: Handles each connected CU-UP via the E1 interface. Multiple CU-UPs
  can be connected to a single CU-CP; a dedicated E1AP instance is created inside the CU-UP Processor for each.
- **[DU Processor](du_processor/README.md)**: Handles each connected DU. Bundles the F1AP entity, SRB PDCP contexts, and
  RRC handler per DU instance. Responsible for creating and managing UE RRC and PDCP contexts when UEs attach to the DU.
- **[RRC UE](../rrc/ue/README.md)**: Per-UE RRC state machine and the coroutine-based procedures that drive it. Encodes
  and decodes the RRC messages exchanged with the UE, and owns the UE's SRB lifecycle.
- **[SRB PDCP](pdcp/README.md)**: Per-UE PDCP entities for SRB1 and SRB2, owned by the DU Processor. Bridges F1AP and
  RRC on the SRB data path, handling encryption, decryption, integrity protection, and security configuration.
- **[UE Manager](ue_manager/README.md)**: Central UE lifecycle manager. Allocates and removes UE contexts, provides UE
  lookups by PCI/C-RNTI and I-RNTI, and owns per-UE task schedulers.
- **[UE Security Manager](ue_security_manager/README.md)**: Holds the per-UE NR security context. Selects AS algorithms,
  derives RRC and UP keys, and supports horizontal key derivation for handover and reestablishment.
- **[UP Resource Manager](up_resource_manager/README.md)**: Maintains the per-UE user-plane resource state. Validates
  NGAP PDU session requests, allocates DRB IDs, and computes E1AP and F1AP configuration updates.
- **[Cell Measurement Manager](cell_meas_manager/README.md)**: Tracks cell measurement configurations and neighbor
  relationships. Notifies the Mobility Manager when a neighbor cell becomes better than the serving cell.
- **[Mobility Manager](mobility_manager/README.md)**: Orchestrates handover decisions and mobility procedures
  (intra/inter-gNB, conditional handover). Interfaces with the Cell Measurement Manager, NGAP, F1AP, and XnAP.
- **[UE Location Manager](ue_location_manager/README.md)**: Manages per-UE location reporting configuration from the AMF
  and generates location reports from UE measurement data.
- **[Metrics Handler](metrics_handler/README.md)**: Aggregates performance counters from all sub-components and delivers
  periodic reports to registered consumers.
- **Logical Cell Controller**: Holds one logical cell per configured or reported cell, also while no DU serves it. A
  logical cell keeps the administrative state and the barred state that the operator sets, and the operational state at
  the DU. The controller implements the operator cell commands and decides at F1 Setup which reported cells to activate.

## Interfaces

Each interface is terminated by its own protocol layer, documented separately:

- **F1-c**: Control plane interface with the DU (TS 38.473), see [F1AP (CU-CP side)](../f1ap/cu_cp/README.md).
- **N2**: Control plane interface with the 5G Core AMF (TS 38.413), see [NGAP](../ngap/README.md).
- **E1**: Interface with the CU-UP (TS 37.483), see [E1AP (CU-CP side)](../e1ap/cu_cp/README.md).
- **Xn-c**: Inter-gNB control plane interface for handover coordination (TS 38.423), see [XnAP](../xnap/README.md).
- **NRPPa**: Interface with the Location Management Function (LMF) for UE positioning (TS 38.455), see
  [NRPPa](../nrppa/README.md). NRPPa PDUs are tunnelled over N2 by NGAP.
- **E2**: Interface with the near-RT RIC (O-RAN). The E2 agent is not part of the CU-CP. It lives in `lib/e2`, and the
  O-CU-CP wrapper (`o_cu_cp_with_e2_impl`) composes it with the CU-CP. For this reason, it does not appear in the
  diagram above.

---

## Procedures

### Infrastructure Setup

Procedures that bring the CU-CP's interfaces and cells into service. The CU-CP connects to every configured AMF on
startup and runs NG Setup. The DU and the CU-UP start F1 Setup and E1 Setup towards the CU-CP. The CU-CP runs Xn Setup
towards each configured peer gNB. The per-message flows are in the protocol layer READMEs.

| Procedure                                                                                            | Layer or file                                    | 3GPP reference                    |
| ---------------------------------------------------------------------------------------------------- | ------------------------------------------------ | --------------------------------- |
| [F1 Setup](../f1ap/cu_cp/README.md#f1-setup)                                                         | F1AP                                             | TS 38.473 section 8.2.3           |
| [NG Setup](../ngap/README.md#ng-setup)                                                               | NGAP                                             | TS 38.413 section 8.7.1           |
| [E1 Setup](../e1ap/cu_cp/README.md#e1-setup)                                                         | E1AP                                             | TS 37.483 section 8.2.3           |
| [Xn Setup](../xnap/README.md#xn-setup)                                                               | XnAP                                             | TS 38.423 section 8.4.1           |
| AMF Connection Setup                                                                                 | `routines/amf_connection_setup_routine.cpp`      | TS 38.413 section 8.7.1           |
| AMF Reconnection                                                                                     | `routines/amf_reconnection_routine.cpp`          | TS 38.413 section 8.7.1           |
| AMF Connection Loss                                                                                  | `routines/amf_connection_loss_routine.cpp`       | -                                 |
| AMF Connection Removal                                                                               | `routines/amf_connection_removal_routine.cpp`    | -                                 |
| Cell Activation                                                                                      | `routines/cell_activation_routine.cpp`           | TS 38.473 section 8.2.5           |
| Cell Deactivation                                                                                    | `routines/cell_deactivation_routine.cpp`         | TS 38.473 section 8.2.5           |
| Cell Barring                                                                                         | `routines/cell_barring_routine.cpp`              | TS 38.473 section 8.2.5           |
| Served Cells Update                                                                                  | `cu_cp_impl.cpp` (`handle_served_cells_updated`) | TS 38.423 section 8.4.2           |
| [Reference Time Information Reporting](../f1ap/cu_cp/README.md#reference-time-information-reporting) | F1AP                                             | TS 38.473 sections 8.12.1, 8.12.2 |

#### AMF Connection Setup and Reconnection

The CU-CP Controller connects to the AMFs on startup with `amf_connection_setup_routine`. The routine takes the
configured AMFs one after the other. For each AMF, it sets up the N2 TNL association and runs one NG Setup. The routine
stops at the first AMF that fails. The CU-CP Controller then starts `amf_reconnection_routine` for each AMF that is not
connected, so the CU-CP does not need the AMF to accept it on startup.

`amf_reconnection_routine` waits for the retry time, and then retries the TNL association until it is set up. After an
NG Setup Failure, it waits for the retry time or for the Time to Wait of the AMF, whichever is longer (TS 38.413 section
8.7.1.3). It then removes the TNL association and starts again. After a successful NG Setup, the CU-CP activates the
cells of the PLMNs that the AMF serves and that the operator did not lock. It then bars again the activated cells that
the operator barred.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant Ctrl as CU-CP Controller
        participant NGAP
    end
    participant AMF

    loop Until the NG Setup succeeds
        Ctrl->>NGAP: handle_amf_tnl_connection_request()
        NGAP->>AMF: SCTP association setup
        Ctrl->>NGAP: handle_ng_setup_request()
        NGAP->>AMF: NGSetupRequest
        alt AMF accepts
            AMF->>NGAP: NGSetupResponse
        else AMF rejects
            AMF->>NGAP: NGSetupFailure (Time to Wait)
            Ctrl->>NGAP: handle_amf_disconnection_request()
            Note over Ctrl: Wait for the retry time or the Time to Wait
        end
    end
    Ctrl->>CUCPP: handle_amf_reconnection()
    Note over CUCPP: Find the deactivated cells of the AMF PLMNs that are not locked
    CUCPP->>F1AP: handle_configuration_update() (cells to activate)
    F1AP->>DU: F1AP GNBCUConfigurationUpdate
    Note over DU: Bring the cells into service
    DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    opt Some of the cells are barred
        CUCPP->>F1AP: handle_configuration_update() (cells to bar)
        F1AP->>DU: F1AP GNBCUConfigurationUpdate
        DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    end
```

#### AMF Connection Loss

Runs when NGAP loses the N2 TNL association to an AMF. `amf_connection_loss_routine` marks the AMF as not connected. It
finds the lost PLMNs: the PLMNs of the AMF that no other connected AMF serves. The UE Manager rejects new UEs of the
lost PLMNs. The routine then runs the cell deactivation routine without the bar stage. It releases the UEs of the lost
AMF locally, with a transport cause, and deactivates every cell that serves a lost PLMN. Finally, it starts the AMF
reconnection.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant Ctrl as CU-CP Controller
        participant NGAP
    end
    participant AMF

    Note over NGAP,AMF: N2 TNL association lost
    NGAP->>CUCPP: on_n2_disconnection()
    CUCPP->>Ctrl: handle_amf_connection_loss()
    Note over CUCPP: Find the lost PLMNs, block new UEs of these PLMNs
    par For each UE of the lost AMF
        CUCPP->>F1AP: UEContextReleaseCommand (RRCRelease)
        F1AP->>DU: F1AP UEContextReleaseCommand
        DU->>UE: RRCRelease
        DU->>F1AP: F1AP UEContextReleaseComplete
    end
    CUCPP->>F1AP: handle_configuration_update() (cells to deactivate)
    F1AP->>DU: F1AP GNBCUConfigurationUpdate
    Note over DU: Take the cells of the lost PLMNs out of service
    DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    CUCPP->>Ctrl: reconnect_to_amf()
    Note over Ctrl: Run the AMF reconnection, then unblock the PLMNs
```

#### AMF Connection Removal

Runs when the CU-CP stops. `amf_connection_removal_routine` removes the N2 TNL association of each AMF, one after the
other, and marks each AMF as not connected.

#### Cell Activation

Brings the DUs' served cells into service (TS 38.473 section 8.2.5). The Logical Cell Controller activates a cell only
while the operator has not locked it and an AMF that serves one of its PLMNs is connected. The activation happens at
three points:

- At F1 Setup, the CU-CP lists the cells in the Cells to be Activated List of the F1 Setup Response. The other reported
  cells stay dormant.
- When an AMF connects, the CU-CP activates the dormant cells of its PLMNs, see
  [AMF Connection Setup and Reconnection](#amf-connection-setup-and-reconnection).
- When the operator unlocks a cell, `cell_activation_routine` sends a gNB-CU Configuration Update.

After the activation, the CU-CP bars the cell again if the operator barred it. A cell that the DU reports in the Cells
Failed to be Activated List stays disabled.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant LCC as Logical Cell Controller
    end

    alt F1 Setup
        DU->>F1AP: F1AP F1SetupRequest (served cells)
        F1AP->>LCC: handle_du_cells_reported()
        Note over LCC: Select the unlocked cells with a connected AMF
        F1AP->>DU: F1AP F1SetupResponse (cells to be activated)
    else Operator unlocks a cell
        LCC->>F1AP: handle_configuration_update() (cells to activate)
        F1AP->>DU: F1AP GNBCUConfigurationUpdate
        Note over DU: Bring the cells into service
        DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    end
    opt The operator barred the cell
        LCC->>F1AP: handle_configuration_update() (cells to bar)
        F1AP->>DU: F1AP GNBCUConfigurationUpdate
        DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    end
```

#### Cell Deactivation

Takes a cell out of service when the operator locks it (TS 38.473 section 8.2.5). The CU-CP drives a graceful stop in
three stages, so that the behavior does not depend on DU-specific cell-stop handling. First, the CU-CP bars the cell, so
that idle UEs reselect away. Then it releases the UEs of the cell in parallel. Last, it deactivates the cell. A failed
bar does not stop the routine. The administrative state of the cell becomes locked when the deactivation succeeds. The
AMF connection loss uses the same routine without the bar stage.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant LCC as Logical Cell Controller
        participant CUCPP as CU-CP
    end

    Note over LCC: Operator locks the cell, state becomes shutting down
    LCC->>F1AP: handle_configuration_update() (cells to bar)
    F1AP->>DU: F1AP GNBCUConfigurationUpdate
    Note over DU: Bar the cell so idle UEs reselect away
    DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    par For each UE of the cell
        LCC->>CUCPP: handle_ue_context_release_command()
        CUCPP->>F1AP: UEContextReleaseCommand (RRCRelease)
        F1AP->>DU: F1AP UEContextReleaseCommand
        DU->>UE: RRCRelease
        DU->>F1AP: F1AP UEContextReleaseComplete
    end
    LCC->>F1AP: handle_configuration_update() (cells to deactivate)
    F1AP->>DU: F1AP GNBCUConfigurationUpdate
    Note over DU: Take the cell out of service
    DU->>F1AP: F1AP GNBCUConfigurationUpdateAcknowledge
    Note over LCC: State becomes locked
```

#### Cell Barring

Bars or unbars a cell when the operator asks for it (TS 38.473 section 8.2.5). `cell_barring_routine` sends a gNB-CU
Configuration Update with the Cells to be Barred List. The Logical Cell Controller keeps the barred state of the cell.
For a deactivated cell, it only records the state and applies it at the next activation.

#### Served Cells Update

Keeps the Xn peers informed of the cells that this node serves. The DU Processor notifies the CU-CP after an F1 Setup, a
gNB-DU Configuration Update and a gNB-CU Configuration Update. The CU-CP then tells each XnAP instance to compare the
served cells with the cells that it advertised to its peer. If they differ, XnAP sends an
[NG-RAN node Configuration Update](../xnap/README.md#ng-ran-node-configuration-update) with the added, modified and
deleted cells (TS 38.423 section 8.4.2).

---

### Connection Establishment

Procedures that take a UE from its first uplink message to a fully configured connection.

| Procedure                                                            | File                                                            | 3GPP reference          |
| -------------------------------------------------------------------- | --------------------------------------------------------------- | ----------------------- |
| [RRC Setup](../rrc/ue/README.md#rrc-setup)                           | RRC UE                                                          | TS 38.331 section 5.3.3 |
| Initial Context Setup                                                | `routines/initial_context_setup_routine.cpp`                    | TS 38.413 section 8.3.1 |
| [Reroute NAS Request](../ngap/README.md#reroute-nas-request)         | `cu_cp_impl.cpp` (`handle_reroute_nas_request`)                 | TS 38.413 section 8.6.5 |
| [UE Context Modification](../ngap/README.md#ue-context-modification) | `cu_cp_impl.cpp` (`handle_new_ue_context_modification_request`) | TS 38.413 section 8.3.4 |

#### RRC Setup

Establishes the initial RRC connection for a UE (TS 38.331 section 5.3.3). The F1AP layer creates the UE context in the
DU Processor on the first uplink message. The CU-CP admits the UE only when an AMF and a CU-UP are connected and at
least one AMF accepts the establishment cause of the UE (TS 38.413 section 8.7.7). The RRC UE procedure creates SRB1 and
exchanges `RRCSetup` / `RRCSetupComplete` with the UE. The CU-CP then selects the AMF of the UE from the selected PLMN,
the registered GUAMI, the 5G-S-TMSI and the requested slices, and binds the UE to its NGAP. The RRC UE forwards the NAS
PDU to this AMF.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant DUP as DU Processor
        participant PDCP as SRB PDCP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant NGAP
    end
    participant AMF

    UE->>DU: RRCSetupRequest (UL-CCCH)
    DU->>F1AP: Initial UL RRC Message Transfer
    F1AP->>DUP: on_ue_rrc_context_creation_request()
    Note over DUP: Allocate UE, create PDCP context, connect F1AP/PDCP/RRC
    DUP->>RRC: add_ue()
    F1AP->>RRC: on_ul_ccch_pdu() [RRCSetupRequest]
    RRC->>CUCPP: on_ue_setup_request()
    Note over CUCPP: Check the connected AMF and CU-UP, and the AMF overload
    alt UE not admitted
        RRC->>F1AP: RRCReject (SRB0)
        F1AP->>DU: F1AP UEContextReleaseCommand
        DU->>UE: RRCReject (DL-CCCH)
    else UE admitted
        Note over RRC: Create SRB1
        RRC->>F1AP: handle_dl_rrc_message_transfer() [RRCSetup]
        F1AP->>DU: DL RRC Message Transfer
        DU->>UE: RRCSetup (DL-CCCH)
        Note over RRC: Await RRCSetupComplete (T300)
        UE->>DU: RRCSetupComplete (UL-DCCH)
        DU->>F1AP: UL RRC Message Transfer
        F1AP->>PDCP: on_ul_dcch_pdu() [RRCSetupComplete]
        Note over PDCP: Decrypt and deliver to RRC
        PDCP->>RRC: handle_ul_dcch_pdu() [RRCSetupComplete]
        Note over RRC: Validate selected PLMN
        RRC->>CUCPP: on_ue_setup_complete_received()
        Note over CUCPP: Select the AMF, bind the UE to its NGAP
        alt No AMF accepts the UE
            Note over RRC: Request the release of the UE
        else AMF selected
            Note over RRC: UE state becomes Connected
            RRC->>NGAP: on_initial_ue_message()
            NGAP->>AMF: Initial UE Message (NAS PDU)
            Note over AMF: Begin NAS authentication
        end
    end
```

#### Initial Context Setup

Triggered by the AMF after NAS authentication to activate AS security and optionally set up PDU sessions (TS 38.413
section 8.3.1). The CU-CP initializes the security context, gets the `SecurityModeCommand` from the RRC UE and sends it
to the UE inside the F1AP UE Context Setup Request. It finalizes the security context once the UE confirms. The CU-CP
queries the UE capabilities unless the AMF already provided them. The PDU Session Resource Setup routine sets up the PDU
sessions of the request, and also carries out the RRC reconfiguration. If a step fails, the routine stops and NGAP
answers with an Initial Context Setup Failure that lists all requested PDU sessions as failed.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant RRC as RRC UE
        participant SecMgr as UE Security Manager
        participant CUCPP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: InitialContextSetupRequest
    NGAP->>CUCPP: on_new_initial_context_setup_request()
    CUCPP->>SecMgr: init_security_context()
    Note over SecMgr: Select AS algorithms, derive RRC and UP keys
    CUCPP->>RRC: get_security_mode_command_context()
    Note over RRC: Pack SecurityModeCommand, activate SRB1 PDCP security
    CUCPP->>F1AP: UEContextSetupRequest (SecurityModeCommand in RRC container)
    F1AP->>DU: F1AP UEContextSetupRequest
    Note over DU: Allocate radio resources, forward RRC container on SRB1
    DU->>UE: SecurityModeCommand (DL-DCCH)
    DU->>F1AP: F1AP UEContextSetupResponse
    UE->>DU: SecurityModeComplete (UL-DCCH)
    DU->>RRC: UL RRC Message Transfer
    CUCPP->>SecMgr: finalize_security_context()
    Note over SecMgr: AS security active
    opt UE capabilities not provided by the AMF
        CUCPP->>RRC: Trigger UE Capability Transfer
        RRC->>UE: UECapabilityEnquiry (DL-DCCH)
        UE->>RRC: UECapabilityInformation
    end
    alt PDU sessions requested
        Note over CUCPP: Run PDU Session Resource Setup:<br/>E1AP bearer setup, F1AP UE Context Modification, RRCReconfiguration
    else No PDU sessions requested
        CUCPP->>RRC: Forward the NAS PDU of the request
    end
    opt UE capabilities not provided by the AMF
        CUCPP->>NGAP: Send the UE radio capabilities
        NGAP->>AMF: UERadioCapabilityInfoIndication
    end
    opt Location reporting requested
        CUCPP->>NGAP: Configure location reporting, send direct LocationReport
    end
    NGAP->>AMF: InitialContextSetupResponse
```

#### Reroute NAS Request

The AMF asks the CU-CP to send the Initial UE Message of a UE to another AMF of an AMF Set (TS 38.413 section 8.6.5).
The CU-CP selects a connected AMF of this AMF Set that supports the PLMN of the UE. It binds the UE to the NGAP of this
AMF and sends the Initial UE Message again. If no AMF is found, or the new NGAP cannot send the message, the UE stays
bound to the first AMF and NGAP releases the UE locally.

#### UE Context Modification

The AMF modifies the UE context (TS 38.413 section 8.3.4). The CU-CP answers with the RRC state of the UE (connected or
inactive) and its user location. If no NGAP exists for the AMF of the UE, the CU-CP answers with a failure.

---

### Bearer Management

Procedures that set up and change the UE's user-plane resources across the CU-UP and the DU.

| Procedure                    | File                                                     | 3GPP reference          |
| ---------------------------- | -------------------------------------------------------- | ----------------------- |
| PDU Session Resource Setup   | `routines/pdu_session_resource_setup_routine.cpp`        | TS 38.413 section 8.2.1 |
| PDU Session Resource Release | `routines/pdu_session_resource_release_routine.cpp`      | TS 38.413 section 8.2.2 |
| PDU Session Resource Modify  | `routines/pdu_session_resource_modification_routine.cpp` | TS 38.413 section 8.2.3 |

#### PDU Session Resource Setup

Sets up PDU session resources for a connected UE (TS 38.413 section 8.2.1). The CU-CP configures the CU-UP in two steps.
It sets up the bearer context (or modifies it, if the UE already has one) before it asks the DU for radio resources. It
modifies the bearer context again afterwards, to give the CU-UP the F1-U tunnel endpoints that the DU allocated.

If the DU fails the DRBs of a new bearer context, the CU-CP releases this bearer context at the CU-UP. If a later step
fails, or the DU fails the DRBs of an existing bearer context, the CU-CP sends a UE Context Release Request. After a
successful setup, the CU-CP starts an intra-cell handover if the UP keys need a refresh. When the UE gets its first DRB,
the Mobility Manager can start an automatic conditional handover.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    AMF->>NGAP: PDUSessionResourceSetupRequest
    NGAP->>CUCPP: on_new_pdu_session_resource_setup_request()
    Note over CUCPP: Validate PDU sessions, allocate DRB IDs, map QoS flows to DRBs
    alt No bearer context on the CU-UP yet
        CUCPP->>E1AP: BearerContextSetupRequest
        E1AP->>CUUP: E1AP BearerContextSetupRequest
        Note over CUUP: Allocate PDCP entities and GTP-U tunnels
        CUUP->>E1AP: E1AP BearerContextSetupResponse
    else Bearer context already exists
        CUCPP->>E1AP: BearerContextModificationRequest (new DRBs)
        E1AP->>CUUP: E1AP BearerContextModificationRequest
        Note over CUUP: Add PDCP entities and GTP-U tunnels
        CUUP->>E1AP: E1AP BearerContextModificationResponse
    end
    CUCPP->>F1AP: UEContextModificationRequest (DRBs)
    F1AP->>DU: F1AP UEContextModificationRequest
    Note over DU: Setup DRB radio resources, allocate F1-U tunnel endpoints
    DU->>F1AP: F1AP UEContextModificationResponse
    F1AP->>CUCPP: UEContextModificationResponse
    alt DU fails the DRBs of a new bearer context
        CUCPP->>E1AP: BearerContextReleaseCommand
        E1AP->>CUUP: E1AP BearerContextReleaseCommand
        NGAP->>AMF: PDUSessionResourceSetupResponse (failed list)
    else DU sets up the DRBs
        CUCPP->>E1AP: BearerContextModificationRequest (F1-U tunnel endpoints)
        E1AP->>CUUP: E1AP BearerContextModificationRequest
        Note over CUUP: Point the DRB downlink at the DU's F1-U tunnels
        CUUP->>E1AP: E1AP BearerContextModificationResponse
        CUCPP->>RRC: Trigger RRCReconfiguration (DRBs)
        RRC->>UE: RRCReconfiguration (DL-DCCH)
        Note over UE: Activate data bearers
        UE->>RRC: RRCReconfigurationComplete
        NGAP->>AMF: PDUSessionResourceSetupResponse
    end
```

#### PDU Session Resource Modify

Modifies existing PDU session resources for a connected UE, e.g. to add or remove QoS flows/DRBs (TS 38.413 section
8.2.3). Follows the same E1AP/F1AP/RRC sequence as Setup, but may release bearer resources at E1AP/F1AP instead of only
adding them. If the E1AP or F1AP step fails, the routine answers the AMF with all PDU sessions as failed. If the RRC
reconfiguration fails, the CU-CP also sends a UE Context Release Request. After a successful modification, the CU-CP
starts an intra-cell handover if the UP keys need a refresh.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    AMF->>NGAP: PDUSessionResourceModifyRequest
    NGAP->>CUCPP: on_new_pdu_session_resource_modify_request()
    Note over CUCPP: Validate requested QoS flow/DRB changes
    CUCPP->>E1AP: BearerContextModificationRequest
    E1AP->>CUUP: E1AP BearerContextModificationRequest
    Note over CUUP: Update GTP-U tunnels and PDCP entities
    CUUP->>E1AP: E1AP BearerContextModificationResponse
    CUCPP->>F1AP: UEContextModificationRequest (DRBs)
    F1AP->>DU: F1AP UEContextModificationRequest
    Note over DU: Update DRB radio resources, allocate F1-U tunnel endpoints
    DU->>F1AP: F1AP UEContextModificationResponse
    F1AP->>CUCPP: UEContextModificationResponse
    opt New DRBs were added at the DU
        CUCPP->>E1AP: BearerContextModificationRequest (F1-U tunnel endpoints)
        E1AP->>CUUP: E1AP BearerContextModificationRequest
        Note over CUUP: Point the new DRBs' downlink at the DU's F1-U tunnels
        CUUP->>E1AP: E1AP BearerContextModificationResponse
    end
    CUCPP->>RRC: Trigger RRCReconfiguration (DRBs)
    RRC->>UE: RRCReconfiguration (DL-DCCH)
    Note over UE: Apply updated data bearers
    UE->>RRC: RRCReconfigurationComplete
    NGAP->>AMF: PDUSessionResourceModifyResponse
```

#### PDU Session Resource Release

Releases PDU session resources for a connected UE at the AMF's request (TS 38.413 section 8.2.2). If every PDU session
is being removed, the bearer context is released outright at E1AP instead of being modified. The CU-CP continues when
the CU-UP or the DU fails the release. If the RRC reconfiguration fails, the CU-CP sends a UE Context Release Request.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    AMF->>NGAP: PDUSessionResourceReleaseCommand
    NGAP->>CUCPP: on_new_pdu_session_resource_release_command()
    alt All PDU sessions released
        CUCPP->>E1AP: BearerContextReleaseCommand
        E1AP->>CUUP: E1AP BearerContextReleaseCommand
        Note over CUUP: Release GTP-U tunnels and PDCP entities
        CUUP->>E1AP: E1AP BearerContextReleaseComplete
    else Some PDU sessions remain
        CUCPP->>E1AP: BearerContextModificationRequest
        E1AP->>CUUP: E1AP BearerContextModificationRequest
        Note over CUUP: Release the affected DRBs only
        CUUP->>E1AP: E1AP BearerContextModificationResponse
    end
    CUCPP->>F1AP: UEContextModificationRequest (DRBs to release)
    F1AP->>DU: F1AP UEContextModificationRequest
    Note over DU: Release DRB radio resources
    DU->>F1AP: F1AP UEContextModificationResponse
    F1AP->>CUCPP: UEContextModificationResponse
    CUCPP->>RRC: Trigger RRCReconfiguration (DRBs to release)
    RRC->>UE: RRCReconfiguration (DL-DCCH)
    UE->>RRC: RRCReconfigurationComplete
    NGAP->>AMF: PDUSessionResourceReleaseResponse
```

---

### Mobility

Procedures that move a UE between cells, nodes and RRC states. The handover decision itself is made by the
[Mobility Manager](mobility_manager/README.md); the routines below carry it out.

| Procedure                                                                         | File                                                                                                                                                                                                                                                             | 3GPP reference             |
| --------------------------------------------------------------------------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------------------------- |
| Intra-gNB Handover                                                                | `routines/mobility/intra_cu_handover_routine.cpp`, `routines/mobility/handover_reconfiguration_routine.cpp`, `routines/mobility/intra_cu_handover_target_routine.cpp`                                                                                            | TS 38.401 section 8.2.1.1  |
| [RRC Reestablishment](../rrc/ue/README.md#rrc-reestablishment)                    | `routines/reestablishment_context_modification_routine.cpp`                                                                                                                                                                                                      | TS 38.331 section 5.3.7    |
| [RRC Resume](../rrc/ue/README.md#rrc-resume)                                      | `routines/ue_resume_routine.cpp`                                                                                                                                                                                                                                 | TS 38.331 section 5.3.13   |
| Inter-gNB Handover (N2)                                                           | `routines/mobility/inter_cu_handover_source_routine.cpp`, `routines/mobility/inter_cu_handover_target_routine.cpp`, `routines/mobility/inter_cu_handover_execution_target_routine.cpp`                                                                           | TS 38.413 section 8.4      |
| Inter-gNB Handover (Xn)                                                           | `routines/mobility/inter_cu_handover_source_routine.cpp`, `routines/mobility/inter_cu_handover_target_routine.cpp`, `routines/mobility/inter_cu_handover_execution_target_routine.cpp`                                                                           | TS 38.423 section 8.2      |
| [Handover Cancel (Target)](../xnap/README.md#handover-cancel)                     | `cu_cp_impl.cpp` (`handle_handover_cancel_received`)                                                                                                                                                                                                             | TS 38.423 section 8.2.3    |
| UE Context Retrieval (New Node)                                                   | `routines/mobility/ue_context_retrieval_new_node_routine.cpp`, `routines/mobility/retrieved_context_setup_routine.cpp`, `routines/mobility/retrieved_context_resume_routine.cpp`, `routines/mobility/retrieved_context_path_switch_routine.cpp`                  | TS 38.423 section 8.2.4    |
| [UE Context Retrieval (Old Node)](../xnap/README.md#retrieve-ue-context-old-node) | `cu_cp_impl.cpp` (`handle_xnap_retrieve_ue_context_request`), `routines/mobility/ue_context_retrieval_helpers.cpp`                                                                                                                                               | TS 38.423 section 8.2.4    |
| Conditional Handover                                                              | `routines/mobility/conditional_handover_coordinator_routine.cpp`, `routines/mobility/conditional_handover_reconfiguration_routine.cpp`, `routines/mobility/conditional_handover_source_routine.cpp`, `routines/mobility/conditional_handover_target_routine.cpp` | TS 38.331 section 5.3.5.13 |
| Conditional Handover Cancellation                                                 | `routines/mobility/conditional_handover_cancellation_routine.cpp`                                                                                                                                                                                                | TS 38.331 section 5.3.5.13 |
| Inter-gNB Conditional Handover                                                    | `routines/mobility/inter_cu_conditional_handover_target_execution_routine.cpp`, `routines/mobility/inter_cu_conditional_handover_source_completion_routine.cpp`                                                                                                  | TS 38.423 section 8.2.8    |

#### Intra-gNB Handover

Moves a UE to another cell of this CU-CP without involving the AMF or any peer gNB (TS 38.401 section 8.2.1.1). The
target cell can be on another DU (inter-DU), on the same DU (intra-DU), or be the serving cell itself (intra-cell). The
Mobility Manager starts the inter-DU and intra-DU handovers. The PDU Session Resource Setup and Modify routines start an
intra-cell handover when the UP keys need a refresh.

`intra_cu_handover_routine` sets up a second UE context on the target DU while the UE is still connected to the source.
`handover_reconfiguration_routine` then sends the RRC reconfiguration in an F1AP UE Context Modification Request to the
source DU, which also stops the UE's data transmission there (TS 38.473 section 8.3.4.2).
`intra_cu_handover_target_routine` waits on the target UE for the reconfiguration complete. It then transfers the NGAP,
E1AP and location contexts to the target UE, gives the CU-UP the target DU's F1-U tunnel endpoints and the new UP keys,
activates traffic on the target DU, and releases the source UE context.

Two timers guard the handover. The target UE waits T304 + 1 s for the RRCReconfigurationComplete. The source UE starts a
release timer of T301 + T304 + T311 + 1 s after the F1AP UE Context Modification. If the source UE is not released
before the timer expires, the CU-CP sends a UE Context Release Request for it.

```mermaid
sequenceDiagram
    participant UE
    participant SourceDU as Source DU
    participant CUCPP as CU-CP
    participant TargetDU as Target DU
    participant CUUP as CU-UP

    Note over CUCPP: Mobility Manager or UP key refresh triggers the HO
    CUCPP->>TargetDU: F1AP UEContextSetupRequest (HandoverPreparationInformation)
    Note over TargetDU: Allocate radio resources in the target cell
    TargetDU->>CUCPP: F1AP UEContextSetupResponse (cell group config)
    Note over CUCPP: Create target SRBs, derive new AS keys, pack RRCReconfiguration
    CUCPP->>SourceDU: F1AP UEContextModificationRequest (RRCReconfiguration, stop data transmission)
    SourceDU->>UE: RRCReconfiguration (DL-DCCH)
    SourceDU->>CUCPP: F1AP UEContextModificationResponse
    Note over CUCPP: Start source UE release timer
    Note over UE: Detach from source cell, attach to target cell
    UE->>TargetDU: RRCReconfigurationComplete (UL-DCCH)
    TargetDU->>CUCPP: UL RRC Message Transfer
    Note over CUCPP: Transfer NGAP, E1AP and location context to the target UE
    CUCPP->>CUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints, UP keys)
    Note over CUUP: Point the DRB downlink at the target DU's F1-U tunnels
    CUUP->>CUCPP: E1AP BearerContextModificationResponse
    CUCPP->>TargetDU: F1AP UEContextModificationRequest (RRC reconfiguration complete indication)
    Note over TargetDU: Activate data traffic in the target cell
    CUCPP->>SourceDU: F1AP UEContextReleaseCommand
    Note over SourceDU: Release radio resources
    SourceDU->>CUCPP: F1AP UEContextReleaseComplete
```

#### RRC Reestablishment

Re-establishes the RRC connection after a radio link failure (TS 38.331 section 5.3.7). The CU-CP looks up the old UE
context by PCI and C-RNTI. The RRC UE procedure checks the cause, the state of the old UE and the ShortMAC-I. If no
local context exists, the RRC UE procedure retrieves the context from a peer, see
[UE Context Retrieval](#ue-context-retrieval). The procedure falls back to RRC Setup in these cases:

- The context is not found and cannot be retrieved.
- The cause is reconfigurationFailure, or the configuration forces the fallback.
- The old UE is in a reestablishment already, or its SRB2 and DRBs are not set up.
- The ShortMAC-I is not valid, or the context transfer fails.

After the RRCReestablishmentComplete, `reestablishment_context_modification_routine` updates the CU-UP and the DU and
reconfigures the UE. If it fails, the CU-CP sends a UE Context Release Request.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant DUP as DU Processor
        participant RRC as RRC UE
        participant CUCPP as CU-CP
    end
    participant CUUP as CU-UP

    UE->>DU: RRCReestablishmentRequest (UL-CCCH)
    DU->>F1AP: Initial UL RRC Message Transfer
    F1AP->>DUP: on_ue_rrc_context_creation_request()
    Note over DUP: Allocate new UE and PDCP contexts
    DUP->>RRC: add_ue()
    F1AP->>RRC: on_ul_ccch_pdu() [RRCReestablishmentRequest]
    RRC->>CUCPP: on_rrc_reestablishment_request()
    Note over CUCPP: Look up old UE context by PCI and C-RNTI
    Note over RRC: Check the cause, the old UE and the ShortMAC-I
    alt Checks fail
        RRC->>UE: RRCSetup (fallback)
    else Checks pass
        RRC->>CUCPP: on_ue_transfer_required()
        Note over CUCPP: Transfer context from old UE
        Note over RRC: Update security keys, create SRB1
        RRC->>UE: RRCReestablishment (DL-DCCH)
        UE->>RRC: RRCReestablishmentComplete
        Note over RRC: UE state becomes Connected
        RRC->>CUCPP: on_rrc_reestablishment_context_modification_required()
        CUCPP->>CUUP: E1AP BearerContextModificationRequest (security, PDCP re-establishment)
        CUUP->>CUCPP: E1AP BearerContextModificationResponse
        CUCPP->>DU: F1AP UEContextModificationRequest (SRB2, DRBs)
        DU->>CUCPP: F1AP UEContextModificationResponse
        CUCPP->>CUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints)
        CUUP->>CUCPP: E1AP BearerContextModificationResponse
        CUCPP->>RRC: Trigger RRCReconfiguration (SRB2, DRBs)
        RRC->>UE: RRCReconfiguration (DL-DCCH)
        UE->>RRC: RRCReconfigurationComplete
        RRC->>CUCPP: on_rrc_reestablishment_complete()
        Note over CUCPP: Remove old UE context
    end
```

#### RRC Resume

Resumes a UE from RRC Inactive state (TS 38.331 section 5.3.13). The DU Processor finds the inactive UE by its I-RNTI
and reuses the UE context and its RRC UE. If the AMF of the UE is overloaded, the CU-CP sends an RRCReject and keeps the
UE in RRC Inactive (TS 38.331 section 5.3.15). If the I-RNTI belongs to a peer, the RRC UE retrieves the context, see
[UE Context Retrieval](#ue-context-retrieval). The RRC UE falls back to RRC Setup when the context is not found or the
configuration forces the fallback. The RRC UE verifies the ResumeMAC-I and updates the security keys. The CU-CP stops
the RAN paging timer and the RNA update timer of the UE.

For the resume cause RNA update, `ue_resume_routine` suspends the UE again with new I-RNTIs and restarts the RNA update
timer. For the other causes, it sets up the UE context at the DU and resumes the bearer context at the CU-UP. If a step
fails, the CU-CP releases the UE.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant DUP as DU Processor
        participant RRC as RRC UE
        participant CUCPP as CU-CP
    end
    participant CUUP as CU-UP

    UE->>DU: RRCResumeRequest (UL-CCCH)
    DU->>F1AP: Initial UL RRC Message Transfer
    F1AP->>DUP: on_ue_rrc_context_creation_request()
    Note over DUP: Find the inactive UE by its I-RNTI, check the AMF overload
    alt AMF of the UE overloaded
        DUP->>DU: RRCReject in F1AP UEContextReleaseCommand
    else UE admitted
        Note over DUP: Reuse the inactive UE and its RRC UE
        F1AP->>RRC: on_ul_ccch_pdu() [RRCResumeRequest]
        Note over RRC: Verify ResumeMAC-I, update security keys
        RRC->>CUCPP: on_rrc_resume_request()
        Note over CUCPP: Stop the RAN paging and RNA update timers
        alt Resume cause RNA update
            CUCPP->>DU: F1AP UEContextReleaseCommand (RRCRelease with suspendConfig)
            DU->>UE: RRCRelease (DL-DCCH)
            Note over CUCPP: Restart the RNA update timer
        else Other resume cause
            CUCPP->>DU: F1AP UEContextSetupRequest
            DU->>CUCPP: F1AP UEContextSetupResponse
            CUCPP->>CUUP: E1AP BearerContextModificationRequest (resume, F1-U tunnel endpoints, UP keys)
            CUUP->>CUCPP: E1AP BearerContextModificationResponse
            RRC->>UE: RRCResume (DL-DCCH)
            UE->>RRC: RRCResumeComplete
            Note over RRC: UE state becomes Connected
        end
    end
```

#### Inter-gNB Handover via N2

Used when the Mobility Manager finds no Xn peer for the target gNB-ID. The AMF coordinates the preparation, and the PDCP
state travels through it as an UL/DL RAN Status Transfer. The Mobility Manager sends the Handover Required through NGAP.
The source runs `inter_cu_handover_source_routine` when the Handover Command arrives. The target runs
`inter_cu_handover_target_routine` for the preparation and `inter_cu_handover_execution_target_routine` for the
execution.

When the Handover Command arrives, the source starts a release timer of 1 s (TNGRELOCoverall). The UE Context Release
Command of the AMF stops this timer. If the timer expires, the CU-CP sends a UE Context Release Request for the source
UE.

| Procedure                                                                                      | Layer | 3GPP reference          |
| ---------------------------------------------------------------------------------------------- | ----- | ----------------------- |
| [Handover Preparation (Source)](../ngap/README.md#handover-preparation-source)                 | NGAP  | TS 38.413 section 8.4.1 |
| [Handover Resource Allocation (Target)](../ngap/README.md#handover-resource-allocation-target) | NGAP  | TS 38.413 section 8.4.2 |
| [Handover Notification](../ngap/README.md#handover-notification)                               | NGAP  | TS 38.413 section 8.4.3 |
| [UL RAN Status Transfer](../ngap/README.md#ul-ran-status-transfer)                             | NGAP  | TS 38.413 section 8.4.6 |
| [DL RAN Status Transfer](../ngap/README.md#dl-ran-status-transfer)                             | NGAP  | TS 38.413 section 8.4.7 |

```mermaid
sequenceDiagram
    participant UE
    participant SrcDU as Source DU
    participant SrcCUCP as Source CU-CP
    participant SrcCUUP as Source CU-UP
    participant TgtDU as Target DU
    participant TgtCUCP as Target CU-CP
    participant TgtCUUP as Target CU-UP
    participant AMF

    Note over SrcCUCP: Mobility Manager decides the HO
    Note over SrcCUCP: Propose DL forwarding for every QoS flow
    SrcCUCP->>AMF: NGAP HandoverRequired (RRC container)
    Note over AMF: Select the target gNB
    Note over AMF: Insert a UPF for indirect forwarding or decline
    AMF->>TgtCUCP: NGAP HandoverRequest
    Note over TgtCUCP: Allocate the UE, derive the AS keys from the received security context
    TgtCUCP->>TgtCUUP: E1AP BearerContextSetupRequest
    Note over TgtCUUP: Allocate NG-U endpoints
    Note over TgtCUUP: Allocate the requested DL forwarding endpoints
    TgtCUUP->>TgtCUCP: E1AP BearerContextSetupResponse
    TgtCUCP->>TgtDU: F1AP UEContextSetupRequest (HandoverPreparationInformation)
    Note over TgtDU: Allocate radio resources in the target cell
    TgtDU->>TgtCUCP: F1AP UEContextSetupResponse (cell group config)
    Note over TgtCUCP: Create SRB1 and SRB2
    TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints)
    Note over TgtCUCP: Pack the RRC HandoverCommand
    Note over TgtCUCP: Add the DL forwarding tunnels and the accepted QoS flows
    TgtCUCP->>AMF: NGAP HandoverRequestAcknowledge (RRC container)
    AMF->>SrcCUCP: NGAP HandoverCommand
    Note over SrcCUCP: Start the release timer, unpack the HandoverCommand into an RRCReconfiguration
    SrcCUCP->>SrcDU: F1AP UEContextModificationRequest (RRCReconfiguration, stop data transmission)
    SrcDU->>UE: RRCReconfiguration (DL-DCCH)
    Note over SrcCUCP: Add the DL forwarding tunnels of the HandoverCommand
    SrcCUCP->>SrcCUUP: E1AP BearerContextModificationRequest (PDCP SN status query)
    SrcCUUP->>SrcCUCP: E1AP BearerContextModificationResponse (PDCP SN status)
    SrcCUCP->>AMF: NGAP ULRANStatusTransfer
    Note over UE: Detach from the source cell, attach to the target cell
    par
        AMF->>TgtCUCP: NGAP DLRANStatusTransfer
        TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (PDCP SN status)
    and
        UE->>TgtDU: RRCReconfigurationComplete (UL-DCCH)
        TgtDU->>TgtCUCP: F1AP UL RRC Message Transfer
    end
    TgtCUCP->>AMF: NGAP HandoverNotify
    Note over AMF: Switch the downlink path, release the source
    TgtCUCP->>TgtDU: F1AP UEContextModificationRequest (RRC reconfiguration complete indication)
    Note over TgtDU: Activate data traffic in the target cell
    AMF->>SrcCUCP: NGAP UEContextReleaseCommand
    Note over SrcCUCP: Stop the release timer, release the UE context
```

#### Inter-gNB Handover via Xn

Used when the Mobility Manager finds an Xn peer for the target gNB-ID. The preparation runs directly between the two
nodes and the PDCP state is transferred directly. The AMF is only involved at the end: the target switches the downlink
path with a Path Switch Request, and only then tells the source to release the UE. The source uses the same 1 s release
timer as on N2. The XnAP UE Context Release from the target makes the source release the UE context locally. If the AMF
rejects the Path Switch Request, the target sends a UE Context Release Request.

| Procedure                                                                      | Layer | 3GPP reference          |
| ------------------------------------------------------------------------------ | ----- | ----------------------- |
| [Handover Preparation (Source)](../xnap/README.md#handover-preparation-source) | XnAP  | TS 38.423 section 8.2.1 |
| [Handover Preparation (Target)](../xnap/README.md#handover-preparation-target) | XnAP  | TS 38.423 section 8.2.1 |
| [SN Status Transfer](../xnap/README.md#sn-status-transfer)                     | XnAP  | TS 38.423 section 8.2.2 |
| [UE Context Release](../xnap/README.md#ue-context-release)                     | XnAP  | TS 38.423 section 8.2.7 |
| [Path Switch](../ngap/README.md#path-switch)                                   | NGAP  | TS 38.413 section 8.4.4 |

```mermaid
sequenceDiagram
    participant UE
    participant SrcDU as Source DU
    participant SrcCUCP as Source CU-CP
    participant SrcCUUP as Source CU-UP
    participant TgtDU as Target DU
    participant TgtCUCP as Target CU-CP
    participant TgtCUUP as Target CU-UP
    participant AMF

    Note over SrcCUCP: Mobility Manager decides the HO
    Note over SrcCUCP: Propose DL forwarding for every QoS flow, report the DRB mapping
    SrcCUCP->>TgtCUCP: XnAP HandoverRequest (RRC container)
    Note over TgtCUCP: Allocate the UE, take over the AS keys the source derived
    TgtCUCP->>TgtCUUP: E1AP BearerContextSetupRequest
    Note over TgtCUUP: Allocate NG-U endpoints
    Note over TgtCUUP: Allocate the requested DL forwarding endpoints
    TgtCUUP->>TgtCUCP: E1AP BearerContextSetupResponse
    TgtCUCP->>TgtDU: F1AP UEContextSetupRequest (HandoverPreparationInformation)
    Note over TgtDU: Allocate radio resources in the target cell
    TgtDU->>TgtCUCP: F1AP UEContextSetupResponse (cell group config)
    Note over TgtCUCP: Create SRB1 and SRB2
    TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints)
    Note over TgtCUCP: Pack the RRC HandoverCommand
    Note over TgtCUCP: Add the DL forwarding tunnels and the accepted QoS flows
    TgtCUCP->>SrcCUCP: XnAP HandoverRequestAcknowledge (RRC container)
    Note over SrcCUCP: Start the release timer, unpack the HandoverCommand into an RRCReconfiguration
    SrcCUCP->>SrcDU: F1AP UEContextModificationRequest (RRCReconfiguration, stop data transmission)
    SrcDU->>UE: RRCReconfiguration (DL-DCCH)
    Note over SrcCUCP: Add the DL forwarding tunnels of the HandoverRequestAcknowledge
    SrcCUCP->>SrcCUUP: E1AP BearerContextModificationRequest (PDCP SN status query)
    SrcCUUP->>SrcCUCP: E1AP BearerContextModificationResponse (PDCP SN status)
    Note over SrcCUUP: Forward the DL data over the DRB level tunnels
    SrcCUCP->>TgtCUCP: XnAP SNStatusTransfer
    Note over UE: Detach from the source cell, attach to the target cell
    par
        TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (PDCP SN status)
    and
        UE->>TgtDU: RRCReconfigurationComplete (UL-DCCH)
        TgtDU->>TgtCUCP: F1AP UL RRC Message Transfer
    end
    TgtCUCP->>AMF: NGAP PathSwitchRequest
    Note over AMF: Move the downlink path to the target
    AMF->>TgtCUCP: NGAP PathSwitchRequestAcknowledge
    TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (new UL NG-U endpoints, released sessions)
    TgtCUCP->>SrcCUCP: XnAP UEContextRelease
    Note over SrcCUCP: Release the UE context
    TgtCUCP->>TgtDU: F1AP UEContextModificationRequest (RRC reconfiguration complete indication)
    Note over TgtDU: Activate data traffic in the target cell
```

#### Inter-gNB Handover Data Forwarding

Both inter-gNB handover paths forward the downlink data that the source still holds for the UE to the target (TS 38.300
section 9.2.3.2.3). The handover messages negotiate the forwarding tunnels in four steps:

1. The source proposes DL forwarding for every QoS flow that it hands over. Over Xn, the source also reports the mapping
   of its DRBs to QoS flows.
2. The target asks its CU-UP for the forwarding tunnels in the Bearer Context Setup. A DRB gets its own tunnel when
   three conditions are true: the source has a direct forwarding path, the target keeps the source DRB ID, and the
   source proposed all QoS flows of the DRB. The forwarded PDCP SDUs of this DRB keep their sequence numbers. The other
   proposed QoS flows of the PDU session share one PDU session level tunnel, and travel as SDAP SDUs. The target asks
   for no tunnel for a PDU session that the 5GC marks with Data Forwarding Not Possible.
3. The target sends the tunnels and the accepted QoS flows to the source in the Handover Request Acknowledge.
4. The source gives the tunnels to its CU-UP in the Bearer Context Modification that queries the PDCP SN status. For
   each DRB level tunnel, the source CU-UP creates an Xn-U GTP-U tunnel and starts the PDCP DL forwarding. For a PDU
   session level tunnel, the source CU-UP stores the endpoint.

Over Xn, the source always has a direct path to the target. Over N2, the source reports no direct path, so a 5GC that
forwards inserts a UPF, and the target gets PDU session level tunnels only. The source, the 5GC and the target can each
decline the forwarding. A PDU session without a forwarding tunnel loses the downlink data that the source holds.

#### Handover Cancel (Target)

The source gNB cancels an Xn handover preparation (TS 38.423 section 8.2.3). The target CU-CP cancels the RRC
reconfiguration transaction of the target UE. The waiting execution routine then stops and releases the target UE. A
target UE without an RRC UE is released with a UE Context Release Request.

#### UE Context Retrieval

Serves a UE that turns up at this CU-CP without a local context (TS 38.423 section 8.2.4). This happens when a UE
re-establishes after a radio link failure in a cell of another node, or resumes from RRC Inactive there.
`ue_context_retrieval_new_node_routine` finds the peer: for a reestablishment, the peer that serves the failure cell,
and for a resume, the peer whose gNB ID is in the I-RNTI. It retrieves the context over Xn. The CU-CP then binds the UE
to the AMF of the retrieved GUAMI. The RRC procedure falls back to RRC Setup if no peer is found, the peer rejects the
retrieval, or no AMF of the GUAMI is connected.

The CU-CP brings the UE back into service from the retrieved context. For a reestablishment,
`retrieved_context_setup_routine` runs after the RRCReestablishmentComplete. For a resume,
`retrieved_context_resume_routine` runs before the RRCResume. Both set up the bearers at the CU-UP and the DU with their
full configuration. `retrieved_context_path_switch_routine` then switches the downlink path to this node, and only then
tells the peer to release its context. If the AMF rejects the Path Switch Request, the CU-CP sends a UE Context Release
Request.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant XnAP
        participant NGAP
    end
    participant CUUP as CU-UP
    participant PeerGNB as Peer gNB
    participant AMF

    UE->>DU: RRCReestablishmentRequest or RRCResumeRequest (UL-CCCH)
    DU->>RRC: Initial UL RRC Message Transfer
    Note over RRC: No local context for this UE
    RRC->>CUCPP: on_ue_context_retrieval_required()
    Note over CUCPP: Find the peer from the failure cell or the I-RNTI
    CUCPP->>XnAP: handle_retrieve_ue_context_required()
    XnAP->>PeerGNB: RetrieveUEContextRequest
    Note over PeerGNB: Verify the MAC-I, derive the new AS keys
    PeerGNB->>XnAP: RetrieveUEContextResponse (UE context, PDU sessions)
    Note over CUCPP: Bind the UE to the AMF of the retrieved GUAMI
    alt Reestablishment
        RRC->>UE: RRCReestablishment (DL-DCCH)
        UE->>RRC: RRCReestablishmentComplete
        CUCPP->>CUUP: E1AP BearerContextSetupRequest
        CUUP->>CUCPP: E1AP BearerContextSetupResponse
        CUCPP->>DU: F1AP UEContextModificationRequest (SRB2, DRBs, full configuration)
        DU->>CUCPP: F1AP UEContextModificationResponse (F1-U tunnel endpoints)
        CUCPP->>CUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints)
        CUCPP->>RRC: Trigger RRCReconfiguration (full configuration)
        RRC->>UE: RRCReconfiguration (DL-DCCH)
        UE->>RRC: RRCReconfigurationComplete
    else Resume
        CUCPP->>CUUP: E1AP BearerContextSetupRequest
        CUUP->>CUCPP: E1AP BearerContextSetupResponse
        CUCPP->>DU: F1AP UEContextSetupRequest (SRB2, DRBs)
        DU->>CUCPP: F1AP UEContextSetupResponse (F1-U tunnel endpoints)
        CUCPP->>CUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints)
        RRC->>UE: RRCResume (DL-DCCH, full configuration)
        UE->>RRC: RRCResumeComplete
    end
    CUCPP->>NGAP: Trigger Path Switch
    NGAP->>AMF: PathSwitchRequest
    Note over AMF: Move the downlink path to this node
    AMF->>NGAP: PathSwitchRequestAcknowledge
    CUCPP->>CUUP: E1AP BearerContextModificationRequest (new UL NG-U endpoints, released sessions)
    CUCPP->>XnAP: handle_ue_context_release_required()
    XnAP->>PeerGNB: UEContextRelease
    Note over PeerGNB: Release the UE context
```

On the old node, the CU-CP finds the UE by the failure cell PCI and the C-RNTI, or by the I-RNTI. It checks that the UE
has an NGAP context and a served GUAMI. It verifies the MAC-I, checks that the UE is fully set up, and derives KgNB\*
for the target cell on a copy of the security context. The local UE stays in service until the new node sends the XnAP
UE Context Release, and the CU-CP then releases the UE locally.

#### Conditional Handover Preparation

Prepares one or more candidate target cells ahead of time, so that the UE can execute the handover by itself once its
trigger condition is met (TS 38.331 section 5.3.5.13). An external command starts the conditional handover with
`trigger_conditional_handover()`. If the configuration enables it, the Mobility Manager also starts it automatically
when the UE gets its first DRB, and after a completed conditional handover. Each candidate is either a cell of a local
DU or a cell of a peer gNB reachable over Xn.

`conditional_handover_coordinator_routine` prepares all candidates in parallel. A local candidate gets a target UE
through `intra_cu_handover_routine`, and a peer candidate gets an XnAP Handover Request for a conditional handover.
`conditional_handover_reconfiguration_routine` then asks the source DU for a measurement gap configuration and sends the
conditional RRCReconfiguration to the UE. Data transmission continues on the source DU. After the UE confirms, the
coordinator starts the CHO execution timer.

```mermaid
sequenceDiagram
    participant UE
    participant SrcDU as Source DU
    participant CandDU as DU (Candidate)
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant PeerGNB as Peer gNB (Candidate)

    Note over CUCPP: External command, or automatic trigger
    par For each candidate
        alt Candidate cell served by a local DU
            CUCPP->>CandDU: F1AP UEContextSetupRequest (HandoverPreparationInformation)
            Note over CandDU: Allocate UE context for the candidate cell
            CandDU->>CUCPP: F1AP UEContextSetupResponse
            Note over CUCPP: Pack the RRCReconfiguration of the candidate
        else Candidate cell served by a peer gNB
            CUCPP->>XnAP: handle_handover_request_required() (conditional)
            XnAP->>PeerGNB: HandoverRequest (CHO)
            Note over PeerGNB: Allocate UE context for the candidate cell
            PeerGNB->>XnAP: HandoverRequestAcknowledge
        end
    end
    CUCPP->>SrcDU: F1AP UEContextModificationRequest (MeasConfig)
    SrcDU->>CUCPP: F1AP UEContextModificationResponse (measGapConfig)
    CUCPP->>SrcDU: F1AP UEContextModificationRequest (conditional RRCReconfiguration)
    SrcDU->>UE: RRCReconfiguration (DL-DCCH, condReconfigToAddModList)
    UE->>SrcDU: RRCReconfigurationComplete (UL-DCCH)
    SrcDU->>CUCPP: F1AP UL RRC Message Transfer
    Note over CUCPP: Start the CHO execution timer
    Note over UE: Evaluate the trigger conditions
```

#### Conditional Handover Execution

Once a candidate's trigger condition is met, the UE executes the handover to that cell by itself, without a further
network command. Two events complete the handover on a local candidate. The F1AP Access Success (TS 38.473 section
8.3.8) runs `conditional_handover_source_routine`. This routine stops the CHO execution timer, selects the winning
candidate and cancels the others. The RRCReconfigurationComplete on the target UE runs
`conditional_handover_target_routine`. This routine moves the UE context to the target UE, updates the CU-UP, and
releases the source UE.

The CU-CP cancels a local candidate through its RRC reconfiguration transaction, and the waiting target routine then
releases its target UE. The CU-CP cancels a peer candidate with an XnAP
[Conditional Handover Cancel](../xnap/README.md#conditional-handover-cancel) (TS 38.423 section 8.2.9).

```mermaid
sequenceDiagram
    participant UE
    participant SrcDU as Source DU
    participant TgtDU as DU (Selected Candidate)
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant CUUP as CU-UP
    participant PeerGNB as Peer gNB (Other Candidate)

    Note over UE: CHO trigger condition met
    UE->>TgtDU: Random access in the selected cell
    TgtDU->>CUCPP: F1AP AccessSuccess (NR CGI)
    Note over CUCPP: Stop the CHO execution timer, select the winner
    opt Other local candidates
        Note over CUCPP: Cancel their RRC transactions, release their target UEs
    end
    opt Other peer candidates
        CUCPP->>XnAP: Cancel the candidate
        XnAP->>PeerGNB: ConditionalHandoverCancel
    end
    UE->>TgtDU: RRCReconfigurationComplete (UL-DCCH)
    TgtDU->>CUCPP: F1AP UL RRC Message Transfer
    Note over CUCPP: Transfer NGAP, E1AP and location context to the target UE
    CUCPP->>CUUP: E1AP BearerContextModificationRequest (F1-U tunnel endpoints, UP keys)
    CUUP->>CUCPP: E1AP BearerContextModificationResponse
    CUCPP->>TgtDU: F1AP UEContextModificationRequest (RRC reconfiguration complete indication)
    CUCPP->>SrcDU: F1AP UEContextReleaseCommand
    Note over SrcDU: Release radio resources
    SrcDU->>CUCPP: F1AP UEContextReleaseComplete
```

#### Conditional Handover Cancellation

Runs when the CHO execution timer expires before the UE executes the handover.
`conditional_handover_cancellation_routine` sends an RRCReconfiguration with a condReconfigToRemoveList for all
candidates. It then cancels all candidates in the same way as the execution does.

#### Inter-gNB Conditional Handover

Completes a conditional handover to a candidate of a peer gNB (TS 38.423 section 8.2.8). On the target,
`inter_cu_conditional_handover_target_execution_routine` waits for the RRCReconfigurationComplete. It then sends an XnAP
Handover Success to the source and waits for the SN Status Transfer. The source cancels the other candidates and sends
the PDCP state. The target then switches the path and releases the source over Xn in the same way as an Xn handover.

```mermaid
sequenceDiagram
    participant UE
    participant SrcDU as Source DU
    participant SrcCUCP as Source CU-CP
    participant SrcCUUP as Source CU-UP
    participant TgtDU as Target DU
    participant TgtCUCP as Target CU-CP
    participant TgtCUUP as Target CU-UP
    participant AMF

    Note over UE: CHO trigger condition met
    UE->>TgtDU: RRCReconfigurationComplete (UL-DCCH)
    TgtDU->>TgtCUCP: F1AP UL RRC Message Transfer
    TgtCUCP->>SrcCUCP: XnAP HandoverSuccess
    Note over SrcCUCP: Stop the CHO execution timer, cancel the other candidates
    SrcCUCP->>SrcCUUP: E1AP BearerContextModificationRequest (PDCP SN status query)
    SrcCUUP->>SrcCUCP: E1AP BearerContextModificationResponse (PDCP SN status)
    SrcCUCP->>TgtCUCP: XnAP SNStatusTransfer
    SrcCUCP->>SrcDU: F1AP UEContextReleaseCommand
    Note over SrcCUCP: Release the source UE
    TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (UP keys, PDCP SN status)
    TgtCUCP->>AMF: NGAP PathSwitchRequest
    AMF->>TgtCUCP: NGAP PathSwitchRequestAcknowledge
    TgtCUCP->>TgtCUUP: E1AP BearerContextModificationRequest (new UL NG-U endpoints, released sessions)
    TgtCUCP->>SrcCUCP: XnAP UEContextRelease
    TgtCUCP->>TgtDU: F1AP UEContextModificationRequest (RRC reconfiguration complete indication)
    Note over TgtCUCP: Start the automatic CHO for the new serving cell
```

---

### Connection Release

Procedures that tear down a UE's connection, or park it for a later resume.

| Procedure                  | File                                                  | 3GPP reference                                   |
| -------------------------- | ----------------------------------------------------- | ------------------------------------------------ |
| UE Context Release Request | `routines/ue_amf_context_release_request_routine.cpp` | TS 38.413 section 8.3.2                          |
| UE Context Release         | `routines/ue_context_release_routine.cpp`             | TS 38.413 section 8.3.3                          |
| UE Suspend                 | `routines/ue_suspend_routine.cpp`                     | TS 38.331 section 5.3.8, TS 38.413 section 8.3.5 |
| UE Removal                 | `routines/ue_removal_routine.cpp`                     | -                                                |
| UE Release after Node Loss | `routines/ue_transaction_info_release_routine.cpp`    | TS 38.413 section 8.7.4, TS 37.483 section 8.2.1 |

#### UE Context Release

Releases the UE context following an AMF-initiated release command (TS 38.413 section 8.3.3). The CU-CP uses the same
routine to release a UE locally, for example when the UE has no NGAP context, when the operator locks a cell, or when
the AMF connection is lost. The CU-CP first asks the RRC UE for its release context, which gives the packed `RRCRelease`
and the SRB to send it on. A UE without an RRC UE gets an `RRCReject` on SRB0 instead. The F1AP UE Context Release
Command carries this PDU when the release requires an RRC message, so the DU delivers it to the UE. Bearer contexts at
the CU-UP are released before the DU's radio resources. The routine then removes the UE, see [UE Removal](#ue-removal).

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant F1AP as F1AP (CU)
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    AMF->>NGAP: UEContextReleaseCommand
    NGAP->>CUCPP: on_new_ue_context_release_command()
    CUCPP->>RRC: get_rrc_ue_release_context()
    Note over RRC: Pack RRCRelease, report user location info
    opt UE has PDU sessions
        CUCPP->>E1AP: BearerContextReleaseCommand
        E1AP->>CUUP: E1AP BearerContextReleaseCommand
        Note over CUUP: Release PDCP entities and GTP-U tunnels
        CUUP->>E1AP: E1AP BearerContextReleaseComplete
    end
    CUCPP->>F1AP: UEContextReleaseCommand (RRCRelease in RRC container)
    F1AP->>DU: F1AP UEContextReleaseCommand
    DU->>UE: RRCRelease (DL-DCCH)
    Note over UE: Enter RRC Idle state
    Note over DU: Release radio resources
    DU->>F1AP: F1AP UEContextReleaseComplete
    Note over CUCPP: Remove UE context
    NGAP->>AMF: UEContextReleaseComplete
```

#### UE Context Release Request

Asks the AMF to release a UE that the CU-CP can no longer serve (TS 38.413 section 8.3.2). The request comes from
several places:

- The DU asks for the release over F1AP.
- The CU-UP asks for the bearer context release over E1AP.
- The CU-UP reports bearer inactivity, and the UE cannot enter RRC Inactive, see [UE Suspend](#ue-suspend).
- An RRC or PDCP failure, or a procedure that fails.
- A handover release timer, the RNA update timer or the RAN paging timer expires.

While the handover release timer of the UE runs, the CU-CP ignores the E1AP requests. The AMF answers with a UE Context
Release Command, which runs the UE Context Release procedure above. If no NGAP context exists for the UE, the CU-CP
releases it locally instead of waiting for the AMF.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    alt Requested by the DU
        DU->>F1AP: F1AP UEContextReleaseRequest
        F1AP->>CUCPP: on_du_initiated_ue_context_release_request()
    else Requested by the CU-UP
        CUUP->>E1AP: E1AP BearerContextReleaseRequest
        E1AP->>CUCPP: on_bearer_context_release_request_received()
    else UE inactive, RRC Inactive not possible
        CUUP->>E1AP: E1AP BearerContextInactivityNotification
        E1AP->>CUCPP: on_bearer_context_inactivity_notification_received()
    else Raised inside the CU-CP
        Note over CUCPP: RRC or PDCP failure, failed procedure, or timer expiry
    end
    alt UE has an NGAP context
        CUCPP->>NGAP: handle_ue_context_release_request()
        NGAP->>AMF: UEContextReleaseRequest
        AMF->>NGAP: UEContextReleaseCommand
        Note over CUCPP: Run the UE Context Release procedure
    else No NGAP context
        Note over CUCPP: Release the UE locally
    end
```

#### UE Suspend

Moves a connected UE to RRC Inactive state (TS 38.331 section 5.3.8), and keeps its context for a later RRC Resume. The
CU-UP starts the transition with a Bearer Context Inactivity Notification. The CU-CP suspends the UE only when the
configuration enables RRC Inactive, the UE supports it, and the AMF provided the Core Network Assist Info for Inactive.
Otherwise, the CU-CP sends a UE Context Release Request. The CU-CP ignores the notification while a handover runs or
when the UE is not in RRC Connected state.

The CU-CP marks the UE inactive in the UE Manager, which stores the I-RNTI for the resume lookup. It gets the
`RRCRelease` with the `suspendConfig` from the RRC UE. `ue_suspend_routine` then suspends the bearer context at the
CU-UP and sends the `RRCRelease` in the F1AP UE Context Release Command. It starts the RNA update timer (T380 + 1 s) and
sends an RRC Inactive Transition Report if the AMF asked for it (TS 38.413 section 8.3.5). If a step fails, the routine
sends a UE Context Release Request. If the RNA update timer expires before the UE resumes, the CU-CP sends a UE Context
Release Request.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant UEM as UE Manager
        participant F1AP as F1AP (CU)
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    CUUP->>E1AP: E1AP BearerContextInactivityNotification
    E1AP->>CUCPP: on_bearer_context_inactivity_notification_received()
    Note over CUCPP: Check RRC Inactive support and Core Network Assist Info for Inactive
    CUCPP->>UEM: set_inactive()
    Note over UEM: Store I-RNTI for resume lookup
    CUCPP->>RRC: get_rrc_ue_release_context()
    Note over RRC: Pack RRCRelease with suspendConfig
    CUCPP->>E1AP: BearerContextModificationRequest (suspend)
    E1AP->>CUUP: E1AP BearerContextModificationRequest
    Note over CUUP: Suspend bearer context
    CUUP->>E1AP: E1AP BearerContextModificationResponse
    CUCPP->>F1AP: UEContextReleaseCommand (RRCRelease in RRC container)
    F1AP->>DU: F1AP UEContextReleaseCommand
    DU->>UE: RRCRelease (DL-DCCH, suspendConfig)
    Note over UE: Enter RRC Inactive state
    Note over DU: Release radio resources
    DU->>F1AP: F1AP UEContextReleaseComplete
    Note over CUCPP: Start RNA update timer
    opt RRC Inactive Transition Report requested
        NGAP->>AMF: RRCInactiveTransitionReport
    end
```

#### UE Removal

Removes a UE from all layers of the CU-CP. `ue_removal_routine` removes the RRC UE, the DU Processor adapters, the SRB
PDCP entities, and the E1AP, F1AP, NGAP, NRPPa and XnAP contexts of the UE. It then removes the UE from the UE Manager.
If the UE is the source of a conditional handover, the CU-CP first cancels the candidates.

#### UE Release after Node Loss

Runs when F1AP or E1AP loses the UEs of a DU or a CU-UP: at an F1 Removal (TS 38.473 section 8.2.8), or when the F1AP or
E1AP instance stops. `ue_transaction_info_release_routine` informs the other nodes of the lost UEs. It sends one
[NG Reset](../ngap/README.md#ng-reset) per AMF (TS 38.413 section 8.7.4) and one
[E1 Reset](../e1ap/cu_cp/README.md#e1-reset) per CU-UP that still has a CU-UP Processor (TS 37.483 section 8.2.1). It
then cancels the pending tasks of each lost UE and removes it.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant E1AP as E1AP (CU-CP)
        participant NGAP
    end
    participant CUUP as CU-UP
    participant AMF

    Note over CUCPP: F1AP or E1AP reports the lost UEs
    loop For each AMF of the lost UEs
        CUCPP->>NGAP: handle_ng_reset_message()
        NGAP->>AMF: NGReset (UE-associated)
        AMF->>NGAP: NGResetAcknowledge
    end
    loop For each CU-UP of the lost UEs
        CUCPP->>E1AP: handle_cu_cp_e1_reset_message()
        E1AP->>CUUP: E1AP Reset (UE-associated)
        CUUP->>E1AP: E1AP ResetAcknowledge
    end
    par For each lost UE
        Note over CUCPP: Cancel the pending UE tasks, remove the UE
    end
```

---

### Paging

Procedures that page a UE that is not in RRC Connected state, either on behalf of the core network or from the RAN
itself.

| Procedure           | File                                 | 3GPP reference                                   |
| ------------------- | ------------------------------------ | ------------------------------------------------ |
| CN-initiated Paging | `paging/paging_message_handler.cpp`  | TS 38.413 section 8.5.1, TS 38.473 section 8.7.1 |
| RAN Paging          | `cu_cp_impl.cpp` (`send_ran_paging`) | TS 38.473 section 8.7.1                          |

#### CN-initiated Paging

Delivers a Paging message from the AMF to the DUs (TS 38.413 section 8.5.1). `paging_message_handler` builds one F1AP
Paging per DU. It drops the recommended cells that do not belong to that DU or whose TACs are not in the TAI list. A
Mapped Cell ID of an NTN cell resolves to the served cells it names. The handler then adds the DU's other served cells
with a TAC in the TAI list. A DU left without any matching cell is skipped.

```mermaid
sequenceDiagram
    participant DU as DU (one per connected DU)
    box CU-CP
        participant NGAP
        participant Paging as Paging Message Handler
        participant F1AP as F1AP (CU)
    end
    participant AMF

    AMF->>NGAP: Paging
    NGAP->>Paging: on_paging_message()
    loop For each connected DU
        Note over Paging: Filter the recommended cells by DU and TAI list
        Paging->>F1AP: handle_paging()
        F1AP->>DU: F1AP Paging
        Note over DU: Broadcast paging on the matching cells
    end
```

#### RAN Paging

Pages a UE that the CU-CP suspended to RRC Inactive, so that it resumes and the buffered downlink data can be delivered
(TS 38.473 section 8.7.1). Two events start it: an E1AP DL Data Notification from the CU-UP, and a DL NAS Transport for
the inactive UE. The RRC UE stores the NAS PDU and sends it after the resume. The paging addresses the UE by the full
I-RNTI stored at suspend time, and needs the Core Network Assist Info for Inactive that the AMF supplied.

The paging covers the RAN-based notification area (RNA) of the UE (TS 38.300 section 9.2.2.3). The RNA is the list of
cells of the DU that served the UE at suspend time. The CU-CP lists these cells as recommended cells and sends no TAI
list. For each DU, the paging message handler keeps the recommended cells that the DU serves, and pages only these
cells. A DU that serves no cell of the RNA gets no F1AP Paging.

The CU-CP drops a new request while the RAN paging timer of the UE runs. The timer lasts one hyper frame. If it expires
before the UE resumes, the CU-CP sends a UE Context Release Request with the cause UE in RRC Inactive state not
reachable.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant E1AP as E1AP (CU-CP)
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant Paging as Paging Message Handler
        participant F1AP as F1AP (CU)
    end
    participant CUUP as CU-UP

    alt Downlink data
        CUUP->>E1AP: E1AP DLDataNotification
        E1AP->>CUCPP: on_dl_data_notification_received()
    else DL NAS Transport
        Note over RRC: Store the NAS PDU of the inactive UE
        RRC->>CUCPP: on_ran_paging_required()
    end
    Note over CUCPP: Look up the UE's I-RNTI, drop if the RAN paging timer is running
    CUCPP->>Paging: handle_paging_message() (I-RNTI, RNA cells)
    loop For each connected DU
        Note over Paging: Keep the RNA cells that the DU serves
        opt DU serves a cell of the RNA
            Paging->>F1AP: handle_paging()
            F1AP->>DU: F1AP Paging (RNA cells of this DU)
            DU->>UE: Paging
        end
    end
    Note over CUCPP: Start the RAN paging timer
    alt UE resumes
        Note over UE: Resume with an RRCResumeRequest
    else Timer expires
        Note over CUCPP: Send a UE Context Release Request
    end
```

---

### UE Capabilities

| Procedure                                                            | File   | 3GPP reference          |
| -------------------------------------------------------------------- | ------ | ----------------------- |
| [UE Capability Transfer](../rrc/ue/README.md#ue-capability-transfer) | RRC UE | TS 38.331 section 5.6.1 |

#### UE Capability Transfer

Requests and stores UE radio access capabilities (TS 38.331 section 5.6.1). The Initial Context Setup routine runs it
when the AMF did not provide the capabilities. The RRC UE skips the enquiry when it has the capabilities already. A DL
NAS Transport that carries a UE Capability Info Request makes NGAP send the stored capabilities in a UE Radio Capability
Info Indication, without an enquiry.

```mermaid
sequenceDiagram
    participant UE
    box CU-CP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
    end

    Note over CUCPP,RRC: Triggered during Initial Context Setup
    CUCPP->>RRC: Trigger UE Capability Transfer
    RRC->>UE: UECapabilityEnquiry (DL-DCCH SRB1)
    UE->>RRC: UECapabilityInformation
    Note over RRC: Parse and store NR capabilities
    RRC->>CUCPP: Return capabilities
```

---

### Location Reporting

| Procedure                                                          | File                                                           | 3GPP reference                            |
| ------------------------------------------------------------------ | -------------------------------------------------------------- | ----------------------------------------- |
| [Location Reporting Control](../ngap/README.md#location-reporting) | `cu_cp_impl.cpp` (`handle_location_reporting_control_message`) | TS 38.413 sections 8.12.1, 8.12.2, 8.12.3 |

#### Location Reporting Control

The AMF asks for location reports of a UE (TS 38.413 section 8.12.1). The UE Location Manager stores the requested
reporting type and areas of interest. The CU-CP sends a Location Report at once for a direct request and for a request
that includes the change of serving cell. A request with no reporting type, or one that the UE Location Manager cannot
apply, gets a Location Reporting Failure Indication (TS 38.413 section 8.12.2). After an intra-gNB handover, an RRC
reestablishment and an RRC resume, the CU-CP checks the new location and sends a Location Report if the configuration
asks for it (TS 38.413 section 8.12.3).

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant LocMgr as UE Location Manager
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: LocationReportingControl
    NGAP->>CUCPP: handle_location_reporting_control_message()
    alt Invalid request
        CUCPP->>NGAP: Report the failure
        NGAP->>AMF: LocationReportingFailureIndication
    else Valid request
        CUCPP->>LocMgr: configure_location_reporting()
        opt Direct or change of serving cell
            CUCPP->>NGAP: Send the current location
            NGAP->>AMF: LocationReport
        end
    end
    Note over CUCPP: Later, the UE changes cell
    CUCPP->>LocMgr: get_location_report()
    opt Report required
        CUCPP->>NGAP: Send the new location
        NGAP->>AMF: LocationReport
    end
```

---

### Public Warning System

| Procedure             | File                                         | 3GPP reference                                   |
| --------------------- | -------------------------------------------- | ------------------------------------------------ |
| Write-Replace Warning | `routines/write_replace_warning_routine.cpp` | TS 38.413 section 8.9.1, TS 38.473 section 8.5.1 |

#### Write-Replace Warning

Delivers a Write-Replace Warning request from the AMF to the connected DUs, which broadcast an ETWS (SIB6/SIB7) or CMAS
(SIB8) warning message (TS 38.413 section 8.9.1, TS 38.473 section 8.5.1). The CU-CP maps the warning content to one or
two F1AP requests. A Warning Type gives a SIB6 request, and Warning Message Contents give a SIB7 request (with a Warning
Type) or a SIB8 request (without). A request with only the mandatory IEs gives a SIB8 request with no warning content.
When the warning area is an NR CGI list, the CU-CP sends the requests only to the listed cells, and skips a DU without a
listed cell. A Mapped Cell ID of an NTN cell resolves to the served cells it names. The DUs run in parallel, and each DU
gets its requests one after the other.

```mermaid
sequenceDiagram
    participant DU as DU (one per connected DU)
    box CU-CP
        participant NGAP
        participant CUCPP as CU-CP
        participant F1AP as F1AP (CU)
    end
    participant AMF

    AMF->>NGAP: WriteReplaceWarningRequest
    NGAP->>CUCPP: on_write_replace_warning_request()
    Note over CUCPP: Map warning content to SIB6, SIB7 or SIB8, filter cells by NR CGI list
    par For each DU with a matching cell
        loop For each SIB request
            CUCPP->>F1AP: WriteReplaceWarningRequest
            F1AP->>DU: F1AP WriteReplaceWarningRequest
            Note over DU: Broadcast the warning SIB
            DU->>F1AP: F1AP WriteReplaceWarningResponse
            F1AP->>CUCPP: WriteReplaceWarningResponse
        end
    end
    NGAP->>AMF: WriteReplaceWarningResponse
```

---

### Positioning

The CU-CP terminates NRPPa towards the LMF and relays the resulting requests to the DUs over F1AP. NRPPa PDUs are not
carried on an interface of their own: NGAP tunnels them, UE-associated or not, and hands them to the NRPPa layer. TRP
Information Exchange goes through the CU-CP itself, because the answer has to be aggregated across all connected DUs.
Measurement goes to each DU that hosts a requested TRP, and needs a prior TRP Information Exchange. Positioning
Information Exchange and Positioning Activation address the UE's DU.

The per-procedure flows are documented in [NRPPa](../nrppa/README.md), the DU-facing half in
[F1AP](../f1ap/cu_cp/README.md#positioning), and the N2 tunnelling in [NGAP](../ngap/README.md#nrppa-transport).

| Procedure                                                                                   | Layer or file                                                      | 3GPP reference            |
| ------------------------------------------------------------------------------------------- | ------------------------------------------------------------------ | ------------------------- |
| [E-CID Measurement Initiation](../nrppa/README.md#e-cid-measurement-initiation)             | NRPPa                                                              | TS 38.455 section 8.2.1   |
| [E-CID Measurement Report](../nrppa/README.md#e-cid-measurement)                            | NRPPa                                                              | TS 38.455 section 8.2.3   |
| [E-CID Measurement Termination](../nrppa/README.md#e-cid-measurement-termination)           | NRPPa                                                              | TS 38.455 section 8.2.4   |
| [E-CID Measurement Initiation (F1AP)](../f1ap/cu_cp/README.md#e-cid-measurement-initiation) | F1AP                                                               | TS 38.473 section 8.13.12 |
| [Positioning Information Exchange](../nrppa/README.md#positioning-information-exchange)     | NRPPa                                                              | TS 38.455 section 8.2.6   |
| [TRP Information Exchange](../nrppa/README.md#trp-information-exchange)                     | `routines/positioning/trp_information_exchange_routine.cpp`        | TS 38.455 section 8.2.8   |
| [Positioning Activation](../nrppa/README.md#positioning-activation)                         | NRPPa                                                              | TS 38.455 section 8.2.9   |
| [Measurement](../nrppa/README.md#measurement)                                               | NRPPa                                                              | TS 38.455 section 8.5.1   |
| Location Measurement Indication                                                             | `routines/positioning/location_measurement_indication_routine.cpp` | TS 38.331 section 5.5.6   |

#### End-to-End E-CID Positioning

The CU-CP learns where a UE is from the measurement reports it receives for mobility. The Cell Measurement Manager
stores the serving and neighbor cell results in the UE context as it evaluates them. NRPPa answers an E-CID request from
these results with the SS-RSRP, SS-RSRQ, CSI-RSRP and CSI-RSRQ that the LMF asks for. If the UE has not reported yet,
the serving cell is the cell that the UE camps on.

The NR Angle of Arrival comes from the DU. For an on-demand request that asks for it, NRPPa sends an F1AP E-CID
Measurement Initiation to the UE's DU (TS 38.473 section 8.13.12) and adds the DU result. An on-demand request fails
when no result is available. A periodic request leaves out the Angle of Arrival, and fails only when it asks for no
other quantity. At each report timer expiry without results, NRPPa sends no report.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CellMeas as Cell Meas Manager
        participant CUCPP as CU-CP
        participant NRPPa
    end
    participant LMF

    Note over UE,CellMeas: Continuously, driven by mobility
    UE->>DU: MeasurementReport (UL-DCCH)
    DU->>RRC: UL RRC Message Transfer
    RRC->>CellMeas: report_measurement()
    CellMeas->>CUCPP: Store the serving and neighbor cell results in the UE context

    LMF->>NRPPa: E-CID Measurement Initiation Request
    NRPPa->>CUCPP: on_measurement_results_required()
    Note over NRPPa: Build the result: serving cell ID and TAC,<br/>the requested RSRP and RSRQ per cell
    opt On-demand request for the NR Angle of Arrival
        NRPPa->>DU: F1AP E-CID Measurement Initiation Request
        Note over DU: Measure the UL Angle of Arrival
        DU->>NRPPa: F1AP E-CID Measurement Initiation Response
    end
    NRPPa->>LMF: E-CID Measurement Initiation Response
    Note over LMF: Compute the UE location estimate

    loop Periodic mode, on each report timer expiry
        NRPPa->>CUCPP: on_measurement_results_required()
        NRPPa->>LMF: E-CID Measurement Report
    end
    LMF->>NRPPa: E-CID Measurement Termination Command
    Note over NRPPa: Stop the measurement report timer
```

#### End-to-End TRP-Based Positioning

A TRP-based positioning session takes four NRPPa exchanges in sequence, each relayed to the DUs over F1AP. The LMF
learns where the TRPs are and how the UE's SRS is configured, activates that SRS, and then collects the measurements.
TRP and positioning information are typically fetched once per session; activation and measurements repeat as needed.
The individual procedures are documented in [NRPPa](../nrppa/README.md).

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant CUCPP as CU-CP
        participant NRPPa
    end
    participant LMF

    Note over LMF: Step 1 - Retrieve TRP geometry (once per session)
    LMF->>NRPPa: TRP Information Request
    NRPPa->>CUCPP: on_trp_information_request()
    loop For each DU
        CUCPP->>F1AP: TRP Information Request
        F1AP->>DU: F1AP TRPInformationRequest
        Note over DU: Return TRP coordinates and capabilities
        DU->>F1AP: F1AP TRPInformationResponse
        F1AP->>CUCPP: TRP Information Response
    end
    Note over CUCPP: Aggregate the TRP info, skip the DUs that failed
    CUCPP->>NRPPa: TRP Information
    NRPPa->>LMF: TRP Information Response

    Note over LMF: Step 2 - Retrieve UE SRS configuration
    LMF->>NRPPa: Positioning Information Request
    NRPPa->>F1AP: Positioning Information Request
    F1AP->>DU: F1AP PositioningInformationRequest
    Note over DU: Collect UE SRS config
    DU->>F1AP: F1AP PositioningInformationResponse
    F1AP->>NRPPa: Positioning Information Response
    NRPPa->>LMF: Positioning Information Response

    Note over LMF: Step 3 - Activate SRS transmission at DU
    LMF->>NRPPa: Positioning Activation Request
    NRPPa->>F1AP: Positioning Activation Request
    F1AP->>DU: F1AP PositioningActivationRequest
    Note over DU: Activate SRS transmission
    DU->>F1AP: F1AP PositioningActivationResponse
    F1AP->>NRPPa: Positioning Activation Response
    NRPPa->>LMF: Positioning Activation Response
    Note over UE: Transmitting SRS

    Note over LMF: Step 4 - Collect measurements from all TRPs
    LMF->>NRPPa: Measurement Request
    loop For each DU that hosts a requested TRP
        NRPPa->>F1AP: Positioning Measurement Request
        F1AP->>DU: F1AP PositioningMeasurementRequest
        Note over DU: Measure UE SRS (RSTD / RSRP)
        DU->>F1AP: F1AP PositioningMeasurementResponse
        F1AP->>NRPPa: Positioning Measurement Response
    end
    Note over NRPPa: Aggregate results from all DUs
    NRPPa->>LMF: Measurement Response
    Note over LMF: Compute UE position
```

#### Location Measurement Indication

The UE reports that it starts or stops location measurements, for example for DL-TDOA (TS 38.331 section 5.5.6).
`location_measurement_indication_routine` sends the measurement configuration and the ongoing location measurements of
the UE to the DU in an F1AP UE Context Modification Request. If the DU returns a measurement gap configuration, the
routine sends it to the UE in an RRCReconfiguration. The other routines that send an F1AP UE Context Modification to the
DU also include the ongoing location measurements, so the DU keeps the measurement gaps. The ongoing location
measurements stay with the UE over an intra-CU handover, an RRC resume and an RRC reestablishment. The CU-CP sends them
to the DU in the UE Context Setup Request of the handover or the resume. After a reestablishment, the UE releases its
measurement gaps (TS 38.331 section 5.3.7.5), so the CU-CP sends the location measurements in the UE Context
Modification Request and the DU configures the gaps again.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CUCPP as CU-CP
        participant F1AP as F1AP (CU)
    end

    UE->>RRC: LocationMeasurementIndication (UL-DCCH)
    Note over RRC: Store the location measurement info
    RRC->>CUCPP: on_location_measurement_indication()
    CUCPP->>F1AP: UEContextModificationRequest (MeasConfig, location measurement info)
    F1AP->>DU: F1AP UEContextModificationRequest
    Note over DU: Configure the measurement gaps
    DU->>F1AP: F1AP UEContextModificationResponse (measGapConfig, cell group config)
    opt DU returns a measurement gap configuration
        CUCPP->>RRC: Trigger RRCReconfiguration (measGapConfig)
        RRC->>UE: RRCReconfiguration (DL-DCCH)
        UE->>RRC: RRCReconfigurationComplete
    end
```

---

### NTN

Procedures that serve non-terrestrial network (NTN) cells.

| Procedure                | File                                           | 3GPP reference                                      |
| ------------------------ | ---------------------------------------------- | --------------------------------------------------- |
| Coarse UE Location       | RRC UE (`rrc_ue_information_procedure`)        | TS 38.300 section 16.14.8, TS 38.331 section 5.7.10 |
| NTN Configuration Update | `cu_cp_impl.cpp` (`update_ntn_neighbour_info`) | -                                                   |

#### Coarse UE Location

The footprint of an NTN cell can span several tracking areas. For an NTN cell that is configured with location areas,
the RRC UE asks the UE for its coarse location (TS 38.300 section 16.14.8). It sends a UEInformationRequest after AS
security is active (TS 38.331 section 5.7.10). This happens after the PDU Session Resource Setup, on a handover target
UE after the RRCReconfigurationComplete, at an RRC reestablishment, and at a resume with a retrieved context. The RRC UE
stores the reported location. It derives the TAC and the Mapped Cell ID of the UE from it, and the CU-CP adds them to
the user location information that NGAP sends to the AMF.

```mermaid
sequenceDiagram
    participant UE
    box CU-CP
        participant RRC as RRC UE
        participant NGAP
    end
    participant AMF

    Note over RRC: AS security active in an NTN cell
    RRC->>UE: UEInformationRequest (coarseLocationRequest)
    UE->>RRC: UEInformationResponse (coarse location)
    Note over RRC: Store the location, derive the TAC and Mapped Cell ID
    NGAP->>AMF: User location information with the derived TAC and Mapped Cell ID
```

#### NTN Configuration Update

When the configuration has NTN cells, the CU-CP creates an NTN configuration manager. The CU-CP stores the Reference
Time Information that the DUs report for the NTN cells, and the NTN configuration manager uses this store. The manager
runs periodic updates per cell. Each update refreshes the NTN neighbor cell information of the measurement configuration
in the Cell Measurement Manager.
