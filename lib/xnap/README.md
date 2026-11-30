# XnAP

The XnAP layer implements the Xn-C control plane interface between two gNBs (TS 38.423). It lets the two gNBs prepare a
handover without the AMF. It transfers the PDCP sequence number state between the two gNBs. It also retrieves a UE
context from the gNB that last served the UE.

One XnAP instance runs for each Xn-C peer. The instance stores the peer context, which holds the served cells that the
peer advertised. Each XnAP UE context pairs the local XnAP UE ID with the XnAP UE ID of the peer. XnAP translates the
ASN.1 types to the CU-CP types and sends events to the CU-CP through `xnap_cu_cp_notifier`.

The public contract is expressed through `include/ocudu/xnap/xnap.h`.

---

## Procedures

### Association Management

Procedures that set up the Xn-C connection between two gNBs and keep the exchanged served-cell information up to date.

| Procedure                        | File                                                                                    | 3GPP reference          |
| -------------------------------- | --------------------------------------------------------------------------------------- | ----------------------- |
| Xn Setup                         | `xn_setup_procedure.cpp`, `xnap_impl.cpp` (`handle_xn_setup_request`)                   | TS 38.423 section 8.4.1 |
| NG-RAN Node Configuration Update | `ngran_node_cfg_update_procedure.cpp`, `xnap_impl.cpp` (`handle_ngran_node_cfg_update`) | TS 38.423 section 8.4.2 |

#### Xn Setup

Sets up the Xn-C connection between two gNBs and exchanges their served cells (TS 38.423 section 8.4.1). XnAP supports
both roles.

As initiator, XnAP gets the served cells of the CU-CP with `on_served_cells_required()` and sends the XnSetupRequest. If
the peer answers with an XnSetupFailure that contains the Time To Wait IE, XnAP waits for that time and sends the
request again. The procedure fails when the XnSetupFailure has no Time To Wait IE, or when no answer arrives within the
procedure timeout. XnAP validates the XnSetupResponse and stores the peer context.

As responder, XnAP validates the received XnSetupRequest. For a valid request, XnAP stores the peer context and sends an
XnSetupResponse with the served cells of the CU-CP. For an invalid request, XnAP sends an XnSetupFailure.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant PeerGNB as Peer gNB

    alt This gNB starts the setup
        CUCPP->>XnAP: handle_xn_setup_request_required()
        Note over XnAP: Get the served cells from the CU-CP
        XnAP->>PeerGNB: XnSetupRequest
        alt Setup accepted
            PeerGNB->>XnAP: XnSetupResponse
            Note over XnAP: Validate the response, store the peer context
        else Setup rejected with Time To Wait
            PeerGNB->>XnAP: XnSetupFailure
            Note over XnAP: Wait, then send the XnSetupRequest again
        end
        XnAP->>CUCPP: Success or failure
    else Peer starts the setup
        PeerGNB->>XnAP: XnSetupRequest
        Note over XnAP: Validate the request, store the peer context
        XnAP->>PeerGNB: XnSetupResponse or XnSetupFailure
    end
```

#### NG-RAN Node Configuration Update

Keeps the served-cell lists of the two gNBs up to date after the Xn Setup (TS 38.423 section 8.4.2).

The CU-CP starts the procedure towards each connected peer when its served cells change. This happens when a DU connects
or is removed, when a DU reports changed cells in a gNB-DU Configuration Update, and when the CU-CP activates or
deactivates cells with a gNB-CU Configuration Update. XnAP compares the current served cells with the cells that it last
advertised to the peer. It reports only the added, modified and deleted cells. When no cell changed, XnAP sends no
message. When the Xn Setup is not complete, the procedure fails, because the Xn Setup carries the cells. After the
NGRANNodeConfigurationUpdateAcknowledge, XnAP stores the current cells as the advertised cells.

On reception, XnAP applies the deleted, modified and added cells to the stored cell list of the peer. Before the Xn
Setup is complete, XnAP rejects the update with an NGRANNodeConfigurationUpdateFailure.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant PeerGNB as Peer gNB

    alt Own served cells changed
        CUCPP->>XnAP: handle_served_cells_update_required()
        Note over XnAP: Compare the served cells with the advertised cells
        XnAP->>PeerGNB: NGRANNodeConfigurationUpdate
        Note over PeerGNB: Apply the cell changes
        PeerGNB->>XnAP: NGRANNodeConfigurationUpdateAcknowledge
        Note over XnAP: Store the served cells as advertised cells
    else Peer served cells changed
        PeerGNB->>XnAP: NGRANNodeConfigurationUpdate
        alt Xn Setup complete
            Note over XnAP: Apply the cell changes to the peer context
            XnAP->>PeerGNB: NGRANNodeConfigurationUpdateAcknowledge
        else Xn Setup not complete
            XnAP->>PeerGNB: NGRANNodeConfigurationUpdateFailure
        end
    end
```

### Handover

Procedures that coordinate an inter-gNB handover directly between two gNBs, including the PDCP state transfer and the
Conditional Handover (CHO). See also [NGAP](../ngap/README.md) for the handover through the AMF.

| Procedure                     | File                                                                                                                       | 3GPP reference          |
| ----------------------------- | -------------------------------------------------------------------------------------------------------------------------- | ----------------------- |
| Handover Preparation (Source) | `xnap_source_handover_preparation_procedure.cpp`                                                                           | TS 38.423 section 8.2.1 |
| Handover Preparation (Target) | `xnap_target_handover_preparation_procedure.cpp`, `xnap_impl.cpp` (`handle_handover_request`)                              | TS 38.423 section 8.2.1 |
| SN Status Transfer            | `xnap_sn_status_transfer_procedure.cpp`, `xnap_impl.cpp` (`handle_sn_status_transfer_required`)                            | TS 38.423 section 8.2.2 |
| Handover Cancel               | `xnap_source_handover_preparation_procedure.cpp`, `xnap_impl.cpp` (`handle_handover_cancel`, `handle_cho_cancel_required`) | TS 38.423 section 8.2.3 |
| Handover Success              | `xnap_impl.cpp` (`handle_handover_success`, `handle_handover_success_required`)                                            | TS 38.423 section 8.2.8 |
| Conditional Handover Cancel   | `xnap_impl.cpp` (`handle_conditional_ho_cancel`)                                                                           | TS 38.423 section 8.2.9 |
| UE Context Release            | `xnap_impl.cpp` (`handle_ue_context_release`, `handle_ue_context_release_required`)                                        | TS 38.423 section 8.2.7 |

#### Handover End-to-End

Complete flow of an immediate Xn handover (TS 38.423 section 8.2). The source sends the SN Status Transfer right after
the RRCReconfiguration. The target waits for the SN Status Transfer and the RRCReconfigurationComplete in parallel. Then
the target asks the AMF to switch the downlink path with the NGAP Path Switch.

```mermaid
sequenceDiagram
    participant UE
    participant SourceCUCP as Source CU-CP
    participant TargetCUCP as Target CU-CP
    participant AMF

    Note over SourceCUCP: Measurement report triggers the HO decision
    SourceCUCP->>TargetCUCP: HandoverRequest (Xn)
    Note over TargetCUCP: Allocate the UE context and resources
    TargetCUCP->>SourceCUCP: HandoverRequestAcknowledge (Xn)
    SourceCUCP->>UE: RRCReconfiguration
    Note over UE: Move to the target cell
    SourceCUCP->>TargetCUCP: SNStatusTransfer (Xn)
    Note over TargetCUCP: Apply the PDCP COUNT values
    UE->>TargetCUCP: RRCReconfigurationComplete
    TargetCUCP->>AMF: PathSwitchRequest (NGAP)
    Note over AMF: Switch the downlink path to the target
    AMF->>TargetCUCP: PathSwitchRequestAcknowledge (NGAP)
    TargetCUCP->>SourceCUCP: UEContextRelease (Xn)
    Note over SourceCUCP: Release the UE context
```

#### Conditional Handover End-to-End

Complete flow of an Xn CHO (TS 38.423 section 8.2). The source prepares each candidate cell with its own Handover
Preparation. The UE executes the handover when it meets the condition of one candidate. The target of that candidate
sends a Handover Success to the source.

```mermaid
sequenceDiagram
    participant UE
    participant SourceCUCP as Source CU-CP
    participant TargetCUCP as Target CU-CP
    participant AMF

    loop For each candidate cell
        SourceCUCP->>TargetCUCP: HandoverRequest with CHO information (Xn)
        Note over TargetCUCP: Prepare the UE context for the candidate
        TargetCUCP->>SourceCUCP: HandoverRequestAcknowledge (Xn)
    end
    SourceCUCP->>UE: RRCReconfiguration with conditional reconfiguration
    Note over UE: Wait until a candidate meets its condition
    UE->>TargetCUCP: RRCReconfigurationComplete
    TargetCUCP->>SourceCUCP: HandoverSuccess (Xn)
    Note over SourceCUCP: Cancel the other candidates with HandoverCancel
    SourceCUCP->>TargetCUCP: SNStatusTransfer (Xn)
    Note over SourceCUCP: Release the source UE
    TargetCUCP->>AMF: PathSwitchRequest (NGAP)
    AMF->>TargetCUCP: PathSwitchRequestAcknowledge (NGAP)
    TargetCUCP->>SourceCUCP: UEContextRelease (Xn)
```

#### Handover Preparation (Source)

Prepares a handover at the target gNB (TS 38.423 section 8.2.1). The CU-CP starts the procedure for an immediate
handover and for each CHO candidate. XnAP allocates the local XnAP UE ID for the UE. All CHO candidates at one peer
share this ID and the XnAP UE context.

The HandoverRequest carries the UE security context, the PDU sessions and the RRC HandoverPreparationInformation. A PDU
session with QoS flows proposed for downlink forwarding also carries the Data Forwarding and Offloading Info from source
NG-RAN node IE (TS 38.423 section 9.2.1.17). For a CHO, the request carries the Conditional Handover Information Request
IE. This IE includes the CHO time window when the CU-CP sets a CHO timeout. A request without PDU sessions fails before
XnAP sends it.

XnAP starts TXnRELOCprep (1000 ms, TS 38.423 section 9.5) when it sends the request. For an immediate handover, XnAP
also tells the CU-CP that it sent the request (`on_transmission_of_handover_request()`). The CU-CP counts the request in
the handover metrics. XnAP uses the Requested Target Cell Global ID IE to route the answers of parallel CHO
preparations.

For an immediate handover, the HandoverRequestAcknowledge gives the target XnAP UE ID, the RRC container and the Data
Forwarding Info from target NG-RAN node IE (TS 38.423 section 9.2.1.16). XnAP stores the target XnAP UE ID. It gives the
RRC container and the forwarding tunnels to the CU-CP with `on_new_rrc_handover_command()`. The CU-CP sends the HO
command to the UE through the DU and sends the SN Status Transfer to the target. For a CHO candidate, XnAP records the
candidate under its target cell. It returns the RRC container and the target XnAP UE ID to the CU-CP for the conditional
reconfiguration.

A HandoverPreparationFailure ends the procedure with a failure. When TXnRELOCprep expires, XnAP sends a HandoverCancel
to the target.

```mermaid
sequenceDiagram
    box Source CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant TargetGNB as Target gNB

    CUCPP->>XnAP: handle_handover_request_required()
    Note over XnAP: Allocate or reuse the local XnAP UE ID
    XnAP->>TargetGNB: HandoverRequest
    Note over TargetGNB: Allocate resources in the target cell
    alt Immediate handover accepted
        TargetGNB->>XnAP: HandoverRequestAcknowledge
        Note over XnAP: Store the target XnAP UE ID
        XnAP->>CUCPP: on_new_rrc_handover_command()
        Note over CUCPP: Send the HO command and the SN Status Transfer
    else CHO candidate accepted
        TargetGNB->>XnAP: HandoverRequestAcknowledge
        Note over XnAP: Record the candidate under its target cell
        XnAP->>CUCPP: RRC container and target XnAP UE ID
    else Handover rejected
        TargetGNB->>XnAP: HandoverPreparationFailure
        XnAP->>CUCPP: Failure
    else TXnRELOCprep expires
        XnAP->>TargetGNB: HandoverCancel
        XnAP->>CUCPP: Failure
    end
```

#### Handover Preparation (Target)

Admits a UE that a peer gNB hands over to this gNB (TS 38.423 section 8.2.1). XnAP decodes the HandoverRequest,
including the proposed data forwarding and the CHO information. Before it starts the procedure, XnAP asks the CU-CP for
a UE index in the target cell with `request_new_ue_index_allocation()`. Then it gives the received security context to
the CU-CP with `on_handover_request_received()`.

The procedure asks the CU-CP to set up the UE context, the bearers and the DU resources with
`on_xnap_handover_request()`. When the CU-CP accepts, XnAP allocates the local XnAP UE ID and stores the source XnAP UE
ID and the target cell. XnAP sends the HandoverRequestAcknowledge. For the PDU sessions with accepted forwarding, the
acknowledge carries the Data Forwarding Info from target NG-RAN node IE (TS 38.423 section 9.2.1.16). For a CHO, it
carries the target cell in the Conditional Handover Information Acknowledge IE. Then XnAP gives the execution context to
the CU-CP with `on_xn_handover_execution()`. For an immediate handover, the CU-CP waits for the
RRCReconfigurationComplete and the SN Status Transfer. For a CHO, the CU-CP keeps the context until the UE arrives.

XnAP sends a HandoverPreparationFailure in these cases:

- The HandoverRequest is not valid.
- The CU-CP cannot allocate the UE, accept the security context or schedule the procedure.
- The CU-CP rejects the handover.
- No local XnAP UE ID is free.

```mermaid
sequenceDiagram
    box Target CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant SourceGNB as Source gNB

    SourceGNB->>XnAP: HandoverRequest
    XnAP->>CUCPP: request_new_ue_index_allocation()
    XnAP->>CUCPP: on_handover_request_received()
    Note over CUCPP: Store the security context
    XnAP->>CUCPP: on_xnap_handover_request()
    Note over CUCPP: Set up the UE context, bearers and DU resources
    alt Handover accepted
        CUCPP->>XnAP: Handover request acknowledge
        Note over XnAP: Allocate the local XnAP UE ID
        XnAP->>SourceGNB: HandoverRequestAcknowledge
        XnAP->>CUCPP: on_xn_handover_execution()
        Note over CUCPP: Wait for the UE and the SN status
    else Handover rejected
        CUCPP->>XnAP: Handover request failure
        XnAP->>SourceGNB: HandoverPreparationFailure
    end
```

#### SN Status Transfer

Transfers the PDCP COUNT values of the DRBs from the source gNB to the target gNB (TS 38.423 section 8.2.2). The source
CU-CP sends the transfer with `handle_sn_status_transfer_required()`. For an immediate handover, it sends the transfer
right after it sends the HO command to the UE. For a CHO, it sends the transfer after the Handover Success.

The target CU-CP asks XnAP to wait for the transfer with `handle_sn_status_transfer_expected()`. XnAP waits for the
procedure timeout. XnAP finds the XnAP UE context by the Target NG-RAN node UE XnAP ID. It drops a message whose Source
NG-RAN node UE XnAP ID does not match that context.

```mermaid
sequenceDiagram
    box Target CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant SourceGNB as Source gNB

    CUCPP->>XnAP: handle_sn_status_transfer_expected()
    Note over XnAP: Wait for the SNStatusTransfer
    SourceGNB->>XnAP: SNStatusTransfer
    Note over XnAP: Check both XnAP UE IDs, convert the COUNT values
    XnAP->>CUCPP: SN status
    Note over CUCPP: Apply the COUNT values at the CU-UP
```

#### Handover Cancel

Releases a handover that the source prepared at the target (TS 38.423 section 8.2.3). The source sends a HandoverCancel
in two cases:

- TXnRELOCprep expires.
- The CU-CP cancels a prepared CHO candidate. This happens when another candidate wins, when the CHO is cancelled, and
  when the source UE is re-established or released.

For a CHO candidate, the Candidate Cells To Be Cancelled List IE names the cell of the candidate. When the CU-CP cancels
a candidate, XnAP removes the candidate. XnAP removes the local XnAP UE context when no candidate at this peer remains.

On reception, XnAP finds the prepared XnAP UE contexts as follows:

- With the Target NG-RAN node UE XnAP ID, XnAP checks that the source ID matches. If a cell list is present, XnAP also
  checks that it names the cell of that context.
- Without the target ID, XnAP cancels each listed cell that it prepared under the source ID.
- Without the target ID and without a cell list, XnAP cancels the context of the source ID.

For each cancelled context, XnAP asks the CU-CP to release the UE with `on_handover_cancel_received()`. Then XnAP
removes the local XnAP UE context.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant PeerGNB as Peer gNB

    alt Source side
        Note over XnAP: TXnRELOCprep expired or the CU-CP cancels a CHO candidate
        XnAP->>PeerGNB: HandoverCancel
        Note over PeerGNB: Release the prepared UE context
        Note over XnAP: Remove the CHO candidate
    else Target side
        PeerGNB->>XnAP: HandoverCancel
        Note over XnAP: Find the prepared contexts by XnAP UE IDs and cells
        XnAP->>CUCPP: on_handover_cancel_received()
        Note over CUCPP: Release the prepared UE
        Note over XnAP: Remove the local XnAP UE context
    end
```

#### Handover Success

Tells the source which prepared CHO candidate the UE accessed (TS 38.423 section 8.2.8). The target CU-CP sends it with
`handle_handover_success_required()` after it receives the RRCReconfigurationComplete of the UE. The Requested Target
Cell Global ID IE names the cell. Then the target waits for the SN Status Transfer.

On reception, the source checks that it prepared a candidate for the named cell. XnAP stores the Target NG-RAN node UE
XnAP ID of the winning candidate as the peer XnAP UE ID. Then it calls `on_handover_success_received()`. The CU-CP stops
the CHO execution timer and cancels the other candidates. It gets the PDCP state from the CU-UP, sends the SN Status
Transfer to the winning target and releases the source UE.

```mermaid
sequenceDiagram
    box Source CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant TargetGNB as Target gNB

    Note over TargetGNB: UE accessed a prepared candidate cell
    TargetGNB->>XnAP: HandoverSuccess
    Note over XnAP: Check the cell, store the target XnAP UE ID
    XnAP->>CUCPP: on_handover_success_received()
    Note over CUCPP: Stop the CHO timer, cancel the other candidates
    CUCPP->>XnAP: handle_sn_status_transfer_required()
    XnAP->>TargetGNB: SNStatusTransfer
    Note over CUCPP: Release the source UE
```

#### Conditional Handover Cancel

The target sends this message to withdraw CHO candidates that it prepared (TS 38.423 section 8.2.9). XnAP finds the XnAP
UE context by the Source NG-RAN node UE XnAP ID. When the message names cells in the Candidate Cells To Be Cancelled
List IE or the Conditional Reconfigurations To Be Cancelled List IE, XnAP removes those candidates. When the message
names no cells, XnAP removes each candidate prepared under the Target NG-RAN node UE XnAP ID of the sender. XnAP ignores
a cell that it prepared under another target XnAP UE ID. XnAP removes the XnAP UE context when no candidate at this peer
remains.

#### UE Context Release

Tells the old gNB that it can release the UE context (TS 38.423 section 8.2.7). The target CU-CP sends it after the NGAP
Path Switch of a handover. The new node sends it after the NGAP Path Switch of a retrieved UE context. XnAP then removes
its own XnAP UE context, because no further message for the UE arrives.

On reception, XnAP finds the UE by the Source NG-RAN node UE XnAP ID and calls `on_ue_context_release_received()`. The
CU-CP counts a successful inter-gNB handover if the UE executed one. Then the CU-CP releases the UE without an RRC
message. The UE removal also removes the XnAP UE context.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant PeerGNB as Peer gNB

    alt This gNB serves the UE
        Note over CUCPP: Path Switch complete
        CUCPP->>XnAP: handle_ue_context_release_required()
        XnAP->>PeerGNB: UEContextRelease
        Note over PeerGNB: Release the UE context
        Note over XnAP: Remove the local XnAP UE context
    else Peer serves the UE
        PeerGNB->>XnAP: UEContextRelease
        XnAP->>CUCPP: on_ue_context_release_received()
        Note over CUCPP: Release the UE without an RRC message
    end
```

### UE Context Retrieval

Procedures that move a UE context between two gNBs when the UE arrives at a gNB that does not hold the context. This
happens on RRC Reestablishment after a radio link failure, and on RRC Resume from RRC_INACTIVE in a cell of another gNB.
The gNB that the UE arrives at (the new node) asks the gNB that last served the UE (the old node) for the context. The
old node verifies the MAC-I of the UE and derives the key for the target cell. See [RRC UE](../rrc/ue/README.md) for the
procedures that start the retrieval and for the RRC Setup fallback.

| Procedure                      | File                                                                                                      | 3GPP reference          |
| ------------------------------ | --------------------------------------------------------------------------------------------------------- | ----------------------- |
| Retrieve UE Context (New Node) | `xnap_new_node_retrieve_ue_context_procedure.cpp`                                                         | TS 38.423 section 8.2.4 |
| Retrieve UE Context (Old Node) | `xnap_old_node_retrieve_ue_context_procedure.cpp`, `xnap_impl.cpp` (`handle_retrieve_ue_context_request`) | TS 38.423 section 8.2.4 |

#### Retrieve UE Context End-to-End

Complete retrieval flow between the two nodes (TS 38.423 section 8.2.4). The new node finds the peer from the identifier
that the UE sent. The old node finds the UE from the UE Context ID that it allocated before. After the UE connects, the
new node switches the path and releases the context at the old node.

```mermaid
sequenceDiagram
    participant UE
    participant NewNode as New Node
    participant OldNode as Old Node
    participant AMF

    UE->>NewNode: RRCReestablishmentRequest or RRCResumeRequest
    Note over NewNode: Find the peer from the PCI or the I-RNTI
    NewNode->>OldNode: RetrieveUEContextRequest
    Note over OldNode: Find the UE, verify the MAC-I, derive KNG-RAN*
    alt Context accepted
        OldNode->>NewNode: RetrieveUEContextResponse
        NewNode->>UE: RRCReestablishment or RRCResume
        Note over NewNode: Set up the bearers and DU resources, reconfigure the UE
        NewNode->>AMF: PathSwitchRequest (NGAP)
        AMF->>NewNode: PathSwitchRequestAcknowledge (NGAP)
        NewNode->>OldNode: UEContextRelease
        Note over OldNode: Release the UE
    else Request rejected
        OldNode->>NewNode: RetrieveUEContextFailure
        Note over NewNode: Fall back to RRC Setup
    end
```

#### Retrieve UE Context (New Node)

Asks the old node for the UE context (TS 38.423 section 8.2.4). The CU-CP finds the peer and calls
`handle_retrieve_ue_context_required()`. XnAP allocates a local XnAP UE ID and sends the RetrieveUEContextRequest. The
request carries the UE Context ID, the MAC-I and the target cell. The UE Context ID is the C-RNTI and the PCI of the
failed cell, or the I-RNTI. XnAP waits for the answer for the maximum response time that the CU-CP sets.

On a RetrieveUEContextResponse, XnAP stores the XnAP UE ID of the old node as the peer XnAP UE ID and returns the UE
context. The CU-CP sets up the UE from this context. Then it switches the path and sends the UE Context Release to the
old node. On a RetrieveUEContextFailure, a timeout or an invalid response, the CU-CP removes the XnAP UE context and the
UE falls back to RRC Setup.

```mermaid
sequenceDiagram
    box New Node CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant OldNode as Old Node

    CUCPP->>XnAP: handle_retrieve_ue_context_required()
    Note over XnAP: Allocate the local XnAP UE ID
    XnAP->>OldNode: RetrieveUEContextRequest
    Note over OldNode: Find the UE, verify the MAC-I
    alt Context accepted
        OldNode->>XnAP: RetrieveUEContextResponse
        Note over XnAP: Store the XnAP UE ID of the old node
        XnAP->>CUCPP: Retrieved UE context
        Note over CUCPP: Set up the UE, then switch the path
    else Request rejected or timeout
        OldNode->>XnAP: RetrieveUEContextFailure
        XnAP->>CUCPP: Failure
        Note over CUCPP: Remove the XnAP UE context, fall back to RRC Setup
    end
```

#### Retrieve UE Context (Old Node)

Serves a RetrieveUEContextRequest from a peer (TS 38.423 section 8.2.4). XnAP asks the CU-CP to find the UE from the UE
Context ID with `on_xnap_ue_context_id_lookup()`. XnAP finds the target cell in the served cells that the peer
advertised. Then the procedure calls `on_xnap_retrieve_ue_context_request()`. The CU-CP verifies the MAC-I and derives
KNG-RAN\* for the target cell. TS 33.501 section 6.11 gives these steps for RRC Reestablishment, and TS 33.501 section
6.8.2.1.3 gives them for RRC Resume. The CU-CP also collects the GUAMI, the AMF UE NGAP ID, the security context and the
PDU sessions. When the CU-CP accepts the request, XnAP creates the XnAP UE context and sends the
RetrieveUEContextResponse. A rejected request leaves no XnAP UE context.

XnAP sends a RetrieveUEContextFailure in these cases:

- The request is not valid.
- The UE Context ID is unknown.
- The peer did not advertise the target cell.
- XnAP cannot schedule the procedure.
- The CU-CP rejects the request.
- No local XnAP UE ID is free.

```mermaid
sequenceDiagram
    box Old Node CU-CP
        participant CUCPP as CU-CP
        participant XnAP
    end
    participant NewNode as New Node

    NewNode->>XnAP: RetrieveUEContextRequest
    XnAP->>CUCPP: on_xnap_ue_context_id_lookup()
    Note over XnAP: Find the target cell in the peer served cells
    alt UE and target cell found
        XnAP->>CUCPP: on_xnap_retrieve_ue_context_request()
        Note over CUCPP: Verify the MAC-I, derive KNG-RAN*, collect the UE context
        alt Request accepted
            Note over XnAP: Create the XnAP UE context
            XnAP->>NewNode: RetrieveUEContextResponse
        else Request rejected
            XnAP->>NewNode: RetrieveUEContextFailure
        end
    else UE or target cell unknown
        XnAP->>NewNode: RetrieveUEContextFailure
    end
```

### Lifecycle Management

| Procedure | File                       | 3GPP reference |
| --------- | -------------------------- | -------------- |
| XnAP Stop | `xnap_impl.cpp` (`stop()`) | -              |

#### XnAP Stop

Runs when the CU-CP removes the XnAP instance of a peer. This is not a 3GPP procedure. XnAP stops the transactions of
the Xn Setup and of the NG-RAN Node Configuration Update. It cancels all per-UE transactions, so that the waiting
Handover Preparation, SN Status Transfer and Retrieve UE Context procedures fail. The returned task completes when all
UE procedures have finished, including the procedures that wait for a CU-CP notifier. Then the CU-CP removes the
instance.
