# NGAP

The NGAP layer implements the N2 control plane interface between the CU-CP and the AMF (TS 38.413). One `ngap_impl` runs
per AMF connection, and one `ngap_ue_context` per connected UE, identified by the RAN-UE-NGAP-ID and AMF-UE-NGAP-ID
pair.

NGAP handles some incoming PDUs inline and starts a procedure coroutine for the others. It translates the PDUs to the
CU-CP's internal message types across `ngap_cu_cp_notifier`. NGAP only passes two payloads through: NAS PDUs go to the
RRC UE layer via `ngap_rrc_ue_notifier`, and NRPPa PDUs go to the CU-CP, which gives them to the NRPPa layer. NGAP
counts PDU session setups, UE-associated NG connection establishments and CN paging requests in
`ngap_metrics_aggregator`.

The public contract is expressed through `include/ocudu/ngap/ngap.h`.

---

## Procedures

### Interface Management

Procedures that set up, update and reset the N2 interface between the CU-CP and one AMF.

| Procedure                | File                                                | 3GPP reference          |
| ------------------------ | --------------------------------------------------- | ----------------------- |
| N2 TNL Connection        | `ngap_connection_handler.cpp`                       | TS 38.412 section 7     |
| NG Setup                 | `ng_setup_procedure.cpp`                            | TS 38.413 section 8.7.1 |
| NG Reset                 | `ng_reset_procedure.cpp`                            | TS 38.413 section 8.7.4 |
| AMF Configuration Update | `ngap_impl.cpp` (`handle_amf_configuration_update`) | TS 38.413 section 8.7.3 |
| AMF Status Indication    | `ngap_impl.cpp` (`handle_amf_status_indication`)    | TS 38.413 section 8.7.6 |
| Overload Start           | `ngap_impl.cpp` (`handle_overload_start`)           | TS 38.413 section 8.7.7 |
| Overload Stop            | `ngap_impl.cpp` (`handle_overload_stop`)            | TS 38.413 section 8.7.8 |
| Error Indication         | `ngap_impl.cpp` (`handle_error_indication`)         | TS 38.413 section 8.7.5 |

#### N2 TNL Connection

NGAP uses one SCTP association per AMF (TS 38.412 section 7). The CU-CP asks NGAP to connect to the AMF, and NGAP opens
the association through the N2 gateway. When the association drops, NGAP first handles all queued NGAP events. It then
marks the connection as down and tells the CU-CP with `on_n2_disconnection()`. NGAP drops every PDU that it sends while
the association is down. When the CU-CP removes the AMF connection, NGAP closes the TX path and waits until the RX path
is down.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_amf_tnl_connection_request()
    NGAP->>AMF: SCTP association setup
    alt Association drops
        AMF--xNGAP: SCTP association lost
        Note over NGAP: Handle queued events, mark the connection as down
        NGAP->>CUCP: on_n2_disconnection()
    else CU-CP removes the AMF connection
        CUCP->>NGAP: handle_amf_disconnection_request()
        NGAP->>AMF: SCTP association shutdown
        Note over NGAP: Wait until the RX path is down
    end
```

#### NG Setup

Sets up the N2 interface with the AMF (TS 38.413 section 8.7.1). On success, NGAP stores the AMF name, the served GUAMI
list, the relative AMF capacity and the PLMN support list. It also clears the unavailable GUAMIs and the overload state.

If the AMF answers with NGSetupFailure and a Time to Wait, NGAP waits for that time and sends the request again, up to a
configurable number of retries. NGAP does not retry after a timeout, after a failure without Time to Wait, or after the
cause unknown-PLMN-or-SNPN.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_ng_setup_request()
    loop Until success, no retry allowed, or retry limit reached
        NGAP->>AMF: NGSetupRequest
        alt Success
            AMF->>NGAP: NGSetupResponse
            Note over NGAP: Store GUAMI list, AMF capacity and PLMN support
        else Failure with Time to Wait
            AMF->>NGAP: NGSetupFailure
            Note over NGAP: Wait for Time to Wait, then retry
        end
    end
    NGAP->>CUCP: NG setup result
```

#### NG Reset

Resets the UE-associated NG connections of a set of UEs (TS 38.413 section 8.7.4). The CU-CP starts it when a DU or
CU-UP loses the transaction information of its UEs. NGAP sends an NGReset with the "part of NG interface" reset type and
lists every UE that has an NGAP UE context. NGAP then waits for the NGResetAcknowledge. The CU-CP removes the UEs after
the procedure.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_ng_reset_message() [lost UEs]
    NGAP->>AMF: NGReset [part of NG interface]
    Note over AMF: Release the listed UE associations
    AMF->>NGAP: NGResetAcknowledge
    NGAP->>CUCP: Procedure complete
    Note over CUCP: Remove the UEs
```

#### AMF Configuration Update

Updates the stored AMF information (TS 38.413 section 8.7.3). NGAP validates the served GUAMI list and the PLMN support
list. If one of them is not valid, NGAP sends an AMFConfigurationUpdateFailure with the cause semantic-error. Otherwise,
NGAP replaces the stored AMF name, served GUAMI list, relative AMF capacity and PLMN support list with the received
values. The CU-CP uses this information for AMF selection.

NGAP uses one TNL association per AMF. It lists every TNL association that the AMF asks to add as failed to set up in
the acknowledge. It ignores TNL associations to remove or update.

```mermaid
sequenceDiagram
    participant NGAP
    participant AMF

    AMF->>NGAP: AMFConfigurationUpdate
    alt GUAMI list or PLMN support list not valid
        NGAP->>AMF: AMFConfigurationUpdateFailure
    else Valid
        Note over NGAP: Replace the stored AMF information
        NGAP->>AMF: AMFConfigurationUpdateAcknowledge
    end
```

#### AMF Status Indication

Marks GUAMIs of the AMF as unavailable (TS 38.413 section 8.7.6). NGAP stores each unavailable GUAMI together with its
backup AMF name, if present. A new indication for the same GUAMI replaces the stored one. The CU-CP does not select an
unavailable GUAMI for new UEs.

#### Overload Start

Tells the CU-CP that the AMF is overloaded (TS 38.413 section 8.7.7). NGAP stores the overload action, the traffic load
reduction and the per-slice overload items. A new Overload Start replaces the stored state. The CU-CP uses the state to
rank the AMFs for new UEs. It also uses the state to reject RRC setup and RRC resume causes that the overload action
names.

#### Overload Stop

Tells the CU-CP that the AMF is no longer overloaded (TS 38.413 section 8.7.8). NGAP clears the stored overload state.

#### Error Indication

Reports an error that NGAP detects in a received message (TS 38.413 section 8.7.5). NGAP sends an Error Indication in
these cases:

- An incoming UE-associated message names a UE that NGAP does not know.
- An IE fails validation or conversion, for example in Paging, Write-Replace Warning or Location Reporting Control.
- A PDU Session Resource Modify Request is a duplicate of the previous one.
- The CU-CP releases none of the PDU sessions in a PDU Session Resource Release Command.

When the AMF sends an Error Indication without UE IDs, NGAP only logs it. When the Error Indication names an unknown UE,
NGAP answers with an Error Indication. When it names a known UE, NGAP asks the AMF to release the UE. NGAP releases the
UE locally instead if a release request is already pending or if the cause is unknown-local-UE-NGAP-ID.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    alt Unknown UE or invalid IE received
        AMF->>NGAP: NGAP message
        NGAP->>AMF: ErrorIndication
    else Error Indication for a known UE
        AMF->>NGAP: ErrorIndication
        alt Release request pending or cause unknown-local-UE-NGAP-ID
            NGAP->>CUCP: on_new_ue_context_release_command()
            Note over CUCP: Release the UE locally
        else Other cases
            NGAP->>AMF: UEContextReleaseRequest
        end
    end
```

### NAS Transport

Procedures that carry NAS PDUs between the UE and the AMF in both directions. The RRC UE layer packs and unpacks them;
NGAP only relays them and, for the first uplink message of a UE, creates the NGAP UE context.

| Procedure                | File                                                                                 | 3GPP reference            |
| ------------------------ | ------------------------------------------------------------------------------------ | ------------------------- |
| Initial UE Message       | `ngap_impl.cpp` (`handle_initial_ue_message`)                                        | TS 38.413 section 8.6.1   |
| DL NAS Transfer          | `ngap_dl_nas_message_transfer_procedure.cpp`                                         | TS 38.413 section 8.6.2   |
| UL NAS Transport         | `ngap_impl.cpp` (`handle_ul_nas_transport_message`)                                  | TS 38.413 section 8.6.3   |
| Reroute NAS Request      | `ngap_impl.cpp` (`handle_reroute_nas_request`, `handle_rerouted_initial_ue_message`) | TS 38.413 section 8.6.5   |
| UE Association Take-Over | `ngap_impl.cpp` (`take_over_ue_association`, `remove_ue_association`)                | TS 38.413 section 8.6.2.2 |

#### Initial UE Message

Forwards the first uplink NAS PDU of a UE to the AMF and starts the UE's NGAP association (TS 38.413 section 8.6.1).
NGAP allocates the RAN-UE-NGAP-ID, creates the `ngap_ue_context` and starts the PDU session request timer before it
sends the message. NGAP learns the AMF-UE-NGAP-ID from the AMF's first downlink message for that UE.

```mermaid
sequenceDiagram
    participant RRC as RRC UE
    participant NGAP
    participant AMF

    RRC->>NGAP: on_initial_ue_message() [NAS PDU, location info]
    Note over NGAP: Allocate RAN-UE-NGAP-ID, create NGAP UE context
    NGAP->>AMF: InitialUEMessage
    Note over AMF: Begin NAS authentication
```

#### DL NAS Transfer

Forwards a downlink NAS PDU from the AMF to the UE via the RRC layer (TS 38.413 section 8.6.2). NGAP also stores the
UE-AMBR and the Allowed NSSAI if the message contains them. If the AMF requests the UE capabilities and the RRC UE has
them, NGAP also sends a UE Radio Capability Info Indication.

```mermaid
sequenceDiagram
    participant RRC as RRC UE
    participant NGAP
    participant AMF

    AMF->>NGAP: DLNASTransport
    Note over NGAP: Store AMF-UE-NGAP-ID on the first message
    NGAP->>RRC: on_new_pdu() [NAS PDU]
    Note over RRC: Forward NAS PDU to UE via SRB
    opt UE capability info requested and available
        NGAP->>AMF: UERadioCapabilityInfoIndication
    end
```

#### UL NAS Transport

Forwards every subsequent uplink NAS PDU of a UE to the AMF (TS 38.413 section 8.6.3), together with the UE's current
location information.

```mermaid
sequenceDiagram
    participant RRC as RRC UE
    participant NGAP
    participant AMF

    RRC->>NGAP: on_ul_nas_transport_message() [NAS PDU, location info]
    Note over NGAP: Convert the user location info
    NGAP->>AMF: UplinkNASTransport
```

#### Reroute NAS Request

Moves a UE to another AMF of an AMF Set (TS 38.413 section 8.6.5). The Allowed NSSAI and the Partially Allowed NSSAI
together must hold at most 8 S-NSSAIs, and no S-NSSAI can be in both. If the NSSAI is not valid, NGAP releases the UE
locally.

Otherwise, the CU-CP selects another connected AMF of the AMF Set that supports the PLMN of the UE. The NGAP instance of
that AMF sends the InitialUEMessage from the NGAP Message IE again. It adds the AMF Set ID and the NSSAI information of
the request. The old NGAP instance then removes its UE association. If the CU-CP cannot reroute the UE, the old NGAP
instance releases the UE locally.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP1 as NGAP (source AMF)
        participant NGAP2 as NGAP (target AMF)
    end
    participant AMF1 as Source AMF
    participant AMF2 as Target AMF

    AMF1->>NGAP1: RerouteNASRequest
    alt NSSAI not valid
        NGAP1->>CUCP: on_new_ue_context_release_command()
    else NSSAI valid
        NGAP1->>CUCP: on_reroute_nas_request()
        Note over CUCP: Select an AMF of the AMF Set
        alt Target AMF found
            CUCP->>NGAP2: handle_rerouted_initial_ue_message()
            Note over NGAP2: Allocate RAN-UE-NGAP-ID, add AMF Set ID and NSSAI
            NGAP2->>AMF2: InitialUEMessage
            Note over NGAP1: Remove the UE association
        else No target AMF
            NGAP1->>CUCP: on_new_ue_context_release_command()
        end
    end
```

#### UE Association Take-Over

Lets an AMF of an AMF pool use a RAN-UE-NGAP-ID that the CU-CP allocated over another NG interface instance (TS 38.413
section 8.6.2.2). This happens when a DL NAS Transport or an Initial Context Setup Request names a RAN-UE-NGAP-ID that
this NGAP instance does not know. NGAP asks the CU-CP to transfer the UE association. The CU-CP asks the other NGAP
instances to give up the UE.

An NGAP instance gives up the UE only if it sent the InitialUEMessage of the UE and the Initial Context Setup did not
run yet. It also keeps the UE if a release is pending for the UE. The receiving NGAP instance creates the UE context
with the same RAN-UE-NGAP-ID and starts the PDU session request timer. If no NGAP instance gives up the UE, NGAP sends
an Error Indication.

```mermaid
sequenceDiagram
    box CU-CP
        participant NGAP1 as NGAP (old AMF)
        participant CUCP as CU-CP
        participant NGAP2 as NGAP (new AMF)
    end
    participant AMF2 as New AMF

    AMF2->>NGAP2: DLNASTransport [unknown RAN-UE-NGAP-ID]
    NGAP2->>CUCP: on_ue_association_transfer_required()
    CUCP->>NGAP1: remove_ue_association()
    alt Take-over allowed
        Note over NGAP1: Remove the UE association
        NGAP1->>CUCP: UE index
        Note over CUCP: Bind the UE to the new AMF
        CUCP->>NGAP2: UE index
        Note over NGAP2: Create the NGAP UE context
    else Take-over not allowed
        NGAP1->>CUCP: Invalid UE index
        CUCP->>NGAP2: Invalid UE index
        NGAP2->>AMF2: ErrorIndication
    end
```

### UE Context Management

Procedures that create, modify, and release the UE context at the AMF.

| Procedure                      | File                                                               | 3GPP reference          |
| ------------------------------ | ------------------------------------------------------------------ | ----------------------- |
| Initial Context Setup          | `ngap_initial_context_setup_procedure.cpp`                         | TS 38.413 section 8.3.1 |
| UE Context Release Request     | `ngap_impl.cpp` (`handle_ue_context_release_request`)              | TS 38.413 section 8.3.2 |
| UE Context Release             | `ngap_ue_context_release_procedure.cpp`                            | TS 38.413 section 8.3.3 |
| UE Context Modification        | `ngap_ue_context_modification_procedure.cpp`                       | TS 38.413 section 8.3.4 |
| RRC Inactive Transition Report | `ngap_impl.cpp` (`handle_rrc_inactive_transition_report_required`) | TS 38.413 section 8.3.5 |
| PDU Session Request Timer      | `ngap_impl.cpp` (`on_request_pdu_session_timer_expired`)           | -                       |
| Inconsistent UE NGAP ID Pair   | `ngap_impl.cpp` (`handle_inconsistent_ue_id_pair`)                 | TS 38.413 section 10.6  |

#### Initial Context Setup

Activates the UE's security context and optionally establishes PDU sessions, triggered by the AMF after NAS
authentication (TS 38.413 section 8.3.1). NGAP stores the serving GUAMI, the Allowed NSSAI, the Core Network Assistance
Information for RRC Inactive and the RRC Inactive Transition Report Request. After this procedure, no other NGAP
instance can take over the UE.

If NGAP cannot convert the request, it answers with an InitialContextSetupFailure with the cause semantic-error. NGAP
counts all requested PDU sessions as failed in this case. If the CU-CP routine fails, NGAP sends an
InitialContextSetupFailure with the failed PDU sessions.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: InitialContextSetupRequest
    alt Request not valid
        NGAP->>AMF: InitialContextSetupFailure [semantic error]
    else Request valid
        Note over NGAP: Store GUAMI, NSSAI and inactive assistance info
        NGAP->>CUCP: on_new_initial_context_setup_request()
        Note over CUCP: Activate security, set up bearers
        alt Routine succeeds
            CUCP->>NGAP: Initial context setup response
            NGAP->>AMF: InitialContextSetupResponse
        else Routine fails
            CUCP->>NGAP: Initial context setup failure
            NGAP->>AMF: InitialContextSetupFailure
        end
    end
```

#### UE Context Release Request

Asks the AMF to release a UE the RAN can no longer serve (TS 38.413 section 8.3.2), for example after a failed bearer
setup, an inactivity notification or a handover that did not complete. The request is skipped when the UE has no
AMF-UE-NGAP-ID yet, and when a release request or release command is already pending for it, so that a UE is only ever
released once.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_ue_context_release_request()
    Note over NGAP: Skip if no AMF UE ID, or a release is already pending
    NGAP->>AMF: UEContextReleaseRequest
    Note over AMF: Decide on the release
    AMF->>NGAP: UEContextReleaseCommand
    Note over NGAP: Continue with the UE Context Release procedure
```

#### UE Context Release

Releases the UE context following an AMF-initiated release command (TS 38.413 section 8.3.3). The command names the UE
by the AMF-UE-NGAP-ID alone or by the UE NGAP ID pair.

While the release runs, NGAP drops new UE-associated requests for the UE. NGAP stores one Error Indication with the
cause interaction-with-other-procedure for them. NGAP sends this Error Indication after the UEContextReleaseComplete.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: UEContextReleaseCommand
    NGAP->>CUCP: on_new_ue_context_release_command()
    Note over CUCP: Release F1AP context, RRC, and bearers
    CUCP->>NGAP: UE context release complete
    NGAP->>AMF: UEContextReleaseComplete
    opt Request dropped during the release
        NGAP->>AMF: ErrorIndication
    end
```

#### UE Context Modification

Modifies an existing UE context at the request of the AMF (TS 38.413 section 8.3.4). NGAP converts the UE-AMBR, the Core
Network Assistance Information for RRC Inactive and the New GUAMI. If NGAP cannot convert the request, it sends an Error
Indication.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: UEContextModificationRequest
    Note over NGAP: Store UE-AMBR, GUAMI and inactive assistance info
    NGAP->>CUCP: on_new_ue_context_modification_request()
    alt Routine succeeds
        CUCP->>NGAP: UE context modification response
        NGAP->>AMF: UEContextModificationResponse
    else Routine fails
        CUCP->>NGAP: UE context modification failure
        NGAP->>AMF: UEContextModificationFailure
    end
```

#### RRC Inactive Transition Report

Tells the AMF that the UE moved to RRC_INACTIVE (TS 38.413 section 8.3.5). The CU-CP triggers the report after it
suspends the UE. NGAP sends the report only if the Initial Context Setup or the Handover Request asked for a subsequent
state transition report. NGAP skips the report if a release is pending for the UE. If NGAP cannot send the report, the
CU-CP asks the AMF to release the UE.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    Note over CUCP: UE suspended to RRC_INACTIVE
    CUCP->>NGAP: handle_rrc_inactive_transition_report_required()
    opt Subsequent state transition report requested
        NGAP->>AMF: RRCInactiveTransitionReport [inactive, location info]
    end
```

#### PDU Session Request Timer

Releases a UE that does not request a PDU session in time. NGAP starts the timer when it sends the InitialUEMessage and
when it takes over a UE association. NGAP stops the timer on an Initial Context Setup Request with PDU sessions, on a
PDU Session Resource Setup Request and on a UE Context Release Request. When the timer expires and the UE has no
AMF-UE-NGAP-ID, NGAP releases the UE locally. Otherwise, NGAP sends a UEContextReleaseRequest.

#### Inconsistent UE NGAP ID Pair

Handles a received UE NGAP ID pair that does not match the stored pair (TS 38.413 section 10.6). NGAP releases locally
the UE context that holds the received AMF-UE-NGAP-ID with another RAN-UE-NGAP-ID. NGAP also releases locally the UE
context that holds the received RAN-UE-NGAP-ID with another known AMF-UE-NGAP-ID. NGAP then sends an Error Indication
with the received IDs and the cause inconsistent-remote-UE-NGAP-ID.

### PDU Session Management

Procedures that establish, modify, and release user-plane PDU sessions.

| Procedure                    | File                                              | 3GPP reference          |
| ---------------------------- | ------------------------------------------------- | ----------------------- |
| PDU Session Resource Setup   | `ngap_pdu_session_resource_setup_procedure.cpp`   | TS 38.413 section 8.2.1 |
| PDU Session Resource Modify  | `ngap_pdu_session_resource_modify_procedure.cpp`  | TS 38.413 section 8.2.3 |
| PDU Session Resource Release | `ngap_pdu_session_resource_release_procedure.cpp` | TS 38.413 section 8.2.2 |

#### PDU Session Resource Setup

Establishes PDU session resources for a connected UE (TS 38.413 section 8.2.1). If the UE security is not active, NGAP
drops the request and sends an Error Indication. NGAP then validates each PDU session. If no PDU session passes the
validation, NGAP sends the response without a call to the CU-CP.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: PDUSessionResourceSetupRequest
    alt Security not active
        NGAP->>AMF: ErrorIndication
    else Security active
        Note over NGAP: Validate the PDU sessions
        opt At least one PDU session is valid
            NGAP->>CUCP: on_new_pdu_session_resource_setup_request()
            Note over CUCP: Configure E1AP bearers and F1AP UE context
            CUCP->>NGAP: PDU session resource setup response
        end
        Note over NGAP: Merge validation failures, record PDU session metrics
        NGAP->>AMF: PDUSessionResourceSetupResponse
    end
```

#### PDU Session Resource Modify

Modifies existing PDU session resources at the request of the AMF (TS 38.413 section 8.2.3). If the request is a
duplicate of the previous one, NGAP sends an Error Indication. If one or more PDU sessions fail to modify, NGAP asks the
AMF to release the UE after the response.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: PDUSessionResourceModifyRequest
    alt Duplicate request
        NGAP->>AMF: ErrorIndication
    else New request
        Note over NGAP: Validate the PDU sessions
        opt At least one PDU session is valid
            NGAP->>CUCP: on_new_pdu_session_resource_modify_request()
            Note over CUCP: Modify E1AP bearers and F1AP UE context
            CUCP->>NGAP: PDU session resource modify response
        end
        NGAP->>AMF: PDUSessionResourceModifyResponse
        opt A PDU session failed to modify
            NGAP->>AMF: UEContextReleaseRequest
        end
    end
```

#### PDU Session Resource Release

Releases PDU session resources following an AMF command (TS 38.413 section 8.2.2). If the CU-CP releases no PDU session,
NGAP sends an Error Indication with the cause unknown-PDU-session-ID instead of the response.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: PDUSessionResourceReleaseCommand
    NGAP->>CUCP: on_new_pdu_session_resource_release_command()
    Note over CUCP: Release E1AP bearers and F1AP DRBs
    CUCP->>NGAP: PDU session resource release response
    alt At least one PDU session released
        NGAP->>AMF: PDUSessionResourceReleaseResponse
    else No PDU session released
        NGAP->>AMF: ErrorIndication [unknown PDU session ID]
    end
```

### Handover

Procedures that coordinate inter-gNB handover via the AMF. See also [XnAP](../xnap/README.md) for Xn-based direct
handover without AMF involvement.

| Procedure                    | File                                                      | 3GPP reference          |
| ---------------------------- | --------------------------------------------------------- | ----------------------- |
| Handover Preparation         | `ngap_handover_preparation_procedure.cpp`                 | TS 38.413 section 8.4.1 |
| Handover Resource Allocation | `ngap_handover_resource_allocation_procedure.cpp`         | TS 38.413 section 8.4.2 |
| Handover Notification        | `ngap_impl.cpp` (`handle_inter_cu_ho_rrc_recfg_complete`) | TS 38.413 section 8.4.3 |
| Path Switch                  | `ngap_path_switch_procedure.cpp`                          | TS 38.413 section 8.4.4 |
| Handover Cancel              | `ngap_handover_preparation_procedure.cpp`                 | TS 38.413 section 8.4.5 |
| UL RAN Status Transfer       | `ngap_impl.cpp` (`handle_ul_ran_status_transfer`)         | TS 38.413 section 8.4.6 |
| DL RAN Status Transfer       | `ngap_dl_ran_status_transfer_procedure.cpp`               | TS 38.413 section 8.4.7 |

#### Handover End-to-End

Complete NGAP-based inter-gNB handover flow (TS 38.413 section 8.4). The source sends a Handover Required to the AMF,
which selects the target and forwards the request. The source sends its PDCP state to the target through the AMF. After
the UE attaches to the target, the target notifies the AMF, which instructs the source to release the UE context.

```mermaid
sequenceDiagram
    participant UE
    participant SourceCUCP as Source CU-CP
    participant AMF
    participant TargetCUCP as Target CU-CP

    Note over SourceCUCP: Measurement report triggers HO decision
    SourceCUCP->>AMF: HandoverRequired
    Note over AMF: Select target gNB
    AMF->>TargetCUCP: HandoverRequest
    Note over TargetCUCP: Allocate UE context and radio resources
    TargetCUCP->>AMF: HandoverRequestAck
    AMF->>SourceCUCP: HandoverCommand
    SourceCUCP->>UE: RRCReconfiguration (DL-DCCH)
    SourceCUCP->>AMF: ULRANStatusTransfer
    AMF->>TargetCUCP: DLRANStatusTransfer
    Note over UE: Detach from source, attach to target
    UE->>TargetCUCP: RRCReconfigurationComplete
    TargetCUCP->>AMF: HandoverNotify
    Note over AMF: Downlink path switched to target
    AMF->>SourceCUCP: UEContextReleaseCommand
    Note over SourceCUCP: Release UE context
```

#### Handover Preparation (Source)

Initiates inter-gNB handover from the source side (TS 38.413 section 8.4.1). Collects the RRC container from the RRC UE,
sends Handover Required to the AMF, and on receipt of the Handover Command forwards the RRC reconfiguration to CU-CP.
The procedure fails at once if the UE has no PDU session.

NGAP waits for the outcome for the TNGRELOCprep time of 1000 ms. If the time expires, NGAP starts a Handover Cancel. If
the AMF answers with a HandoverPreparationFailure, the procedure fails.

The source proposes every handed-over QoS flow for DL data forwarding in the Source to Target Transparent Container. The
target decides which flows it accepts and over which tunnel (TS 38.300 section 9.2.3.2.3). The source does not indicate
a direct forwarding path, so the 5GC either inserts a UPF for indirect forwarding or rules out forwarding. NGAP decodes
the forwarding tunnels of the Handover Command for each PDU session (TS 38.413 section 9.3.4.10). The CU-CP relays them
to the source CU-UP.

```mermaid
sequenceDiagram
    box CU-CP
        participant RRC as RRC UE
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_handover_preparation_request()
    NGAP->>RRC: on_handover_preparation_message_required()
    Note over RRC: Prepare RRC container for target gNB
    NGAP->>AMF: HandoverRequired
    Note over AMF: Coordinate with target gNB
    alt Success
        AMF->>NGAP: HandoverCommand
        NGAP->>CUCP: on_new_rrc_handover_command()
        Note over CUCP: Deliver HO command to RRC UE
    else Failure
        AMF->>NGAP: HandoverPreparationFailure
        NGAP->>CUCP: Handover preparation failed
    else TNGRELOCprep expires
        Note over NGAP: Start Handover Cancel
        NGAP->>CUCP: Handover preparation failed
    end
```

#### Handover Resource Allocation (Target)

Allocates resources on the target gNB when the AMF sends a Handover Request (TS 38.413 section 8.4.2). NGAP first
allocates a UE index for the target cell and initializes the UE security context. NGAP creates the NGAP UE context only
after the CU-CP acknowledges the request. NGAP then tells the CU-CP to start the handover execution. The CU-CP waits for
the RRCReconfigurationComplete and the DL RAN Status Transfer.

If the request is not valid, or if one of these steps fails, NGAP sends a HandoverFailure.

The Handover Request Acknowledge reports the DL forwarding tunnel that the CU-UP allocated for each admitted PDU session
(TS 38.413 section 9.3.4.11). It also lists the QoS flows that the target accepts for forwarding over that tunnel (TS
38.413 section 9.3.2.13). The target advertises a tunnel only if it accepts forwarding for at least one QoS flow, as TS
38.413 section 8.4.2.2 allows. The target skips a PDU session that the 5GC marks with `DataForwardingNotPossible` (TS
38.413 section 9.3.1.63).

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: HandoverRequest
    NGAP->>CUCP: Allocate UE index, initialize security
    NGAP->>CUCP: on_ngap_handover_request()
    Note over CUCP: Allocate UE context and radio resources
    alt Success
        CUCP->>NGAP: Handover request ack
        Note over NGAP: Create the NGAP UE context
        NGAP->>AMF: HandoverRequestAck
        NGAP->>CUCP: on_n2_handover_execution()
        Note over CUCP: Await RRCReconfigurationComplete and DL RAN Status Transfer
    else Failure
        CUCP->>NGAP: Handover request failure
        NGAP->>AMF: HandoverFailure
    end
```

#### Handover Notification

Tells the AMF that the UE has arrived in the target cell (TS 38.413 section 8.4.3). Sent by the target after the UE
confirms the RRC reconfiguration, and it is what makes the AMF switch the downlink path and release the source.

```mermaid
sequenceDiagram
    box Target CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    Note over CUCP: RRCReconfigurationComplete received in the target cell
    CUCP->>NGAP: handle_inter_cu_ho_rrc_recfg_complete()
    Note over NGAP: Report the target CGI and TAC
    NGAP->>AMF: HandoverNotify
    Note over AMF: Switch the downlink path, release the source
```

#### Path Switch

Asks the AMF to switch the downlink path to this gNB (TS 38.413 section 8.4.4). The CU-CP starts it after an Xn
handover, an Xn conditional handover, or an RRC resume with a UE context retrieved over Xn. NGAP first creates the NGAP
UE context. It allocates a RAN-UE-NGAP-ID and stores the source AMF-UE-NGAP-ID and the serving GUAMI. NGAP waits 5000 ms
for the outcome.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_path_switch_request_required()
    Note over NGAP: Create the NGAP UE context
    NGAP->>AMF: PathSwitchRequest
    alt Success
        AMF->>NGAP: PathSwitchRequestAcknowledge
        Note over NGAP: Convert the NH and NCC
        NGAP->>CUCP: Path switch response
        Note over CUCP: Update the security context
    else Failure
        AMF->>NGAP: PathSwitchRequestFailure
        NGAP->>CUCP: Path switch failure
    else Timeout
        NGAP->>CUCP: Path switch failure
    end
```

#### Handover Cancel

Cancels a handover preparation that gets no answer (TS 38.413 section 8.4.5). The source starts it when TNGRELOCprep
expires. NGAP sends a HandoverCancel with the cause handover-cancelled. NGAP then waits up to 5000 ms for the
HandoverCancelAcknowledge. The handover preparation fails in both cases.

```mermaid
sequenceDiagram
    participant NGAP
    participant AMF

    Note over NGAP: TNGRELOCprep expires
    NGAP->>AMF: HandoverCancel
    AMF->>NGAP: HandoverCancelAcknowledge
    Note over NGAP: Handover preparation fails
```

#### UL RAN Status Transfer

Sends the source's PDCP sequence number state to the AMF, which forwards it to the target as a DL RAN Status Transfer
(TS 38.413 section 8.4.6). Used for AMF-coordinated handover, where the two nodes have no Xn association to transfer the
state directly.

```mermaid
sequenceDiagram
    box Source CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    Note over CUCP: Handover Command received, data transmission stopped
    CUCP->>NGAP: handle_ul_ran_status_transfer()
    Note over NGAP: Pack the DRB COUNT values
    NGAP->>AMF: ULRANStatusTransfer
    Note over AMF: Forward as DLRANStatusTransfer to the target
```

#### DL RAN Status Transfer

Receives PDCP sequence number state forwarded by the AMF from the source gNB to the target during handover (TS 38.413
section 8.4.7). The CU-CP calls into NGAP to await the transfer. NGAP returns the DRB COUNT values as the result of that
call. NGAP waits up to 5000 ms.

```mermaid
sequenceDiagram
    box Target CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    CUCP->>NGAP: handle_dl_ran_status_transfer_required()
    Note over NGAP: Await DLRANStatusTransfer from AMF
    alt Received
        AMF->>NGAP: DLRANStatusTransfer
        NGAP->>CUCP: DRB COUNT values
        Note over CUCP: Apply PDCP COUNT values to target bearers
    else Timeout
        NGAP->>CUCP: Error
    end
```

### Paging Procedures

Procedure that delivers a core-network paging request to the DUs serving the relevant tracking areas.

| Procedure | File                              | 3GPP reference          |
| --------- | --------------------------------- | ----------------------- |
| Paging    | `ngap_impl.cpp` (`handle_paging`) | TS 38.413 section 8.5.1 |

#### Paging

Hands a Paging message from the AMF to the CU-CP for broadcast on the DUs' cells (TS 38.413 section 8.5.1). NGAP
validates the message, records the paging metric and converts it. If the message is not valid, NGAP sends an Error
Indication. The per-DU filtering and fan-out is the CU-CP's, see the [CU-CP](../cu_cp/README.md#cn-initiated-paging)
main README.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: Paging
    Note over NGAP: Validate the message, record the paging metric
    alt Valid
        NGAP->>CUCP: on_paging_message()
        Note over CUCP: Fan out one F1AP Paging per DU
    else Not valid
        NGAP->>AMF: ErrorIndication
    end
```

### Public Warning System

Procedure that delivers a Write-Replace Warning request from the AMF to the CU-CP for broadcast to the DUs.

| Procedure             | File                                             | 3GPP reference          |
| --------------------- | ------------------------------------------------ | ----------------------- |
| Write-Replace Warning | `ngap_impl.cpp` (`handle_write_replace_warning`) | TS 38.413 section 8.9.1 |

#### Write-Replace Warning

Forwards an ETWS/CMAS warning request from the AMF to the CU-CP for broadcast (TS 38.413 section 8.9.1). The CU-CP sends
the request to the DUs that serve the warning area. It sends the request to all DUs if the request has no cell list. If
NGAP cannot convert the request, it sends an Error Indication. See [F1AP](../f1ap/cu_cp/README.md) for the per-DU
broadcast and the [CU-CP](../cu_cp/README.md) main README for the end-to-end fan-out flow.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: WriteReplaceWarningRequest
    NGAP->>CUCP: on_write_replace_warning_request()
    Note over CUCP: Fan out F1AP Write-Replace Warning requests to the DUs
    CUCP->>NGAP: Write-replace warning response
    NGAP->>AMF: WriteReplaceWarningResponse
```

### Location Reporting Procedures

Procedures that configure UE location reporting on behalf of the AMF and deliver the resulting reports. The per-UE
configuration and report generation live in the [UE Location Manager](../cu_cp/ue_location_manager/README.md); NGAP
carries the messages.

| Procedure                             | File                                                                          | 3GPP reference           |
| ------------------------------------- | ----------------------------------------------------------------------------- | ------------------------ |
| Location Reporting Control            | `ngap_impl.cpp` (`handle_location_reporting_control_message`)                 | TS 38.413 section 8.12.1 |
| Location Reporting Failure Indication | `ngap_impl.cpp` (`handle_location_reporting_failure_indication_transmission`) | TS 38.413 section 8.12.2 |
| Location Report                       | `ngap_impl.cpp` (`handle_location_report_transmission`)                       | TS 38.413 section 8.12.3 |

#### Location Reporting

The AMF asks for location reporting in a Location Reporting Control message, or as an IE of the Initial Context Setup
Request or the Handover Request (TS 38.413 section 8.12.1). If NGAP cannot convert a Location Reporting Control message,
it sends an Error Indication. The CU-CP stores the configuration per UE and sends a Location Report whenever the
configured trigger fires, e.g. on a change of serving cell (TS 38.413 section 8.12.3). If reporting cannot be carried
out, a Location Reporting Failure Indication is sent instead (TS 38.413 section 8.12.2).

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: LocationReportingControl
    NGAP->>CUCP: on_location_reporting_control_message()
    Note over CUCP: Store event type and area-of-interest config
    alt Trigger condition met
        CUCP->>NGAP: handle_location_report_transmission()
        NGAP->>AMF: LocationReport
    else Reporting cannot be carried out
        CUCP->>NGAP: handle_location_reporting_failure_indication_transmission()
        NGAP->>AMF: LocationReportingFailureIndication
    end
```

### UE Radio Capability

Procedure that reports the UE's radio capabilities to the AMF so that it can store them for later use.

| Procedure                           | File                                                                       | 3GPP reference           |
| ----------------------------------- | -------------------------------------------------------------------------- | ------------------------ |
| UE Radio Capability Info Indication | `ngap_impl.cpp` (`handle_tx_ue_radio_capability_info_indication_required`) | TS 38.413 section 8.14.1 |

#### UE Radio Capability Info Indication

Reports the UE radio capabilities the RRC layer obtained to the AMF (TS 38.413 section 8.14.1). Scheduled by the Initial
Context Setup routine when the capabilities were queried from the UE rather than provided by the AMF, and by the DL NAS
Transfer procedure when the AMF asks for them.

```mermaid
sequenceDiagram
    box CU-CP
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    Note over CUCP: UE capabilities obtained from the UE
    CUCP->>NGAP: handle_tx_ue_radio_capability_info_indication_required()
    Note over NGAP: Pack the UE radio capability
    NGAP->>AMF: UERadioCapabilityInfoIndication
```

### NRPPa Transport Procedures

Procedures that tunnel NRPPa PDUs between the LMF and the CU-CP over the N2 interface (TS 38.413 section 8.10). NGAP
only routes them; the positioning procedures themselves live in the [NRPPa](../nrppa/README.md) layer.

| Procedure                               | File                                                                                                           | 3GPP reference         |
| --------------------------------------- | -------------------------------------------------------------------------------------------------------------- | ---------------------- |
| DL/UL UE Associated NRPPa Transport     | `ngap_impl.cpp` (`handle_dl_ue_associated_nrppa_transport`, `handle_ul_ue_associated_nrppa_transport`)         | TS 38.413 section 8.10 |
| DL/UL Non UE Associated NRPPa Transport | `ngap_impl.cpp` (`handle_dl_non_ue_associated_nrppa_transport`, `handle_ul_non_ue_associated_nrppa_transport`) | TS 38.413 section 8.10 |

#### NRPPa Transport

Carries NRPPa PDUs in both directions, UE-associated when the PDU concerns a specific UE and non-UE-associated otherwise
(TS 38.413 section 8.10). NGAP stores the routing ID of each downlink PDU. Each NGAP instance keeps only the last
routing ID that it received. NGAP gives the downlink PDU to the CU-CP with the UE index or the AMF index. The CU-CP
gives it to the NRPPa layer. NGAP sends each uplink PDU with the stored routing ID.

```mermaid
sequenceDiagram
    box CU-CP
        participant NRPPa
        participant CUCP as CU-CP
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: DLUEAssociatedNRPPaTransport / DLNonUEAssociatedNRPPaTransport
    Note over NGAP: Store the routing ID
    NGAP->>CUCP: NRPPa PDU [UE index or AMF index]
    CUCP->>NRPPa: handle_new_nrppa_pdu()
    Note over NRPPa: Run the addressed positioning procedure
    NRPPa->>CUCP: on_ul_nrppa_pdu()
    CUCP->>NGAP: NRPPa PDU
    NGAP->>AMF: ULUEAssociatedNRPPaTransport / ULNonUEAssociatedNRPPaTransport [stored routing ID]
```
