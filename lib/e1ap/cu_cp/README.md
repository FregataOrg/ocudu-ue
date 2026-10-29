# E1AP (CU-CP side)

The E1AP CU-CP layer implements the E1 interface between the CU-CP and each connected CU-UP (TS 37.483). One
`e1ap_cu_cp_impl` runs per CU-UP, owned by the [CU-UP Processor](../../cu_cp/cu_up_processor/README.md).

The layer translates between the E1AP ASN.1 types and the CU-CP's internal bearer context types in both directions.
Non-UE-associated requests use a transaction manager that matches each response by its transaction ID. Each UE has its
own event sources for the bearer context responses. The layer finds the UE by the gNB-CU-CP UE E1AP ID in the response.

The E1 Setup Request from the CU-UP goes to the CU-UP Processor through `e1ap_cu_up_processor_notifier`. All other
messages that the CU-UP starts go to the CU-CP through `e1ap_cu_cp_notifier`.

The public contract is expressed through `include/ocudu/e1ap/cu_cp/e1ap_cu_cp.h`. Procedure files are in
[`procedures/`](procedures/).

---

## Procedures

### Association Management

Procedures that establish and reset the E1 connection between the CU-CP and a CU-UP.

| Procedure  | File                                                     | 3GPP reference          |
| ---------- | -------------------------------------------------------- | ----------------------- |
| E1 Setup   | `e1ap_cu_cp_impl.cpp` (`handle_cu_up_e1_setup_response`) | TS 37.483 section 8.2.3 |
| E1 Reset   | `cu_cp_e1_reset_procedure.cpp`                           | TS 37.483 section 8.2.1 |
| E1 Release | `e1_release_procedure.cpp`                               | TS 37.483 section 8.2.7 |

#### E1 Setup

The CU-UP starts the E1 association with a GNB-CU-UP E1 Setup Request (TS 37.483 section 8.2.3). The CU-UP Processor
stores the CU-UP name and ID. It always accepts the CU-UP. The response carries the gNB-CU-CP name.

```mermaid
sequenceDiagram
    participant CUUPP as CU-UP Processor
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUUP->>E1AP: GNB-CU-UP E1 Setup Request
    Note over E1AP: Store the transaction ID
    E1AP->>CUUPP: on_cu_up_e1_setup_request_received()
    Note over CUUPP: Store CU-UP name and ID
    CUUPP->>E1AP: handle_cu_up_e1_setup_response()
    E1AP->>CUUP: GNB-CU-UP E1 Setup Response
```

#### E1 Reset

The CU-CP starts the E1 Reset for the whole E1 interface or for a set of UEs (TS 37.483 section 8.2.1). The UE
transaction info release routine sends a partial reset after the CU-CP loses the transaction information of some UEs. It
lists the UEs of each CU-UP, with cause "transport resource unavailable".

The partial reset includes only UEs that still have an E1AP context. If no such UE remains, the CU-CP does not send the
request. The CU-CP also does not send the request when the E1AP instance is stopping, or when the transaction is already
aborted. The procedure waits for the Reset Acknowledge until the procedure timeout expires.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUCP->>E1AP: handle_cu_cp_e1_reset_message()
    alt E1AP stopping, transaction aborted or no UE to reset
        Note over E1AP: Do not send the request
    else
        E1AP->>CUUP: Reset [all UEs or a list of UEs]
        Note over CUUP: Reset the E1 interface or the listed UE bearer contexts
        CUUP->>E1AP: Reset Acknowledge
    end
```

#### E1 Release

The CU-UP starts the E1 Release to tear down the E1 association (TS 37.483 section 8.2.7). The procedure runs on the
CU-UP Processor's task scheduler. While it runs, the layer drops every Bearer Context Release Command.

The procedure asks the CU-CP to release each UE that is still active on the CU-UP. Then it waits in steps of 10 ms until
no E1AP UE context remains. After that it notifies the CU-CP and sends the response.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUUP->>E1AP: E1 Release Request
    loop For each UE on this CU-UP
        E1AP->>CUCP: on_ue_release_required()
        Note over CUCP: Release the UE
    end
    Note over E1AP: Wait until no UE context remains
    E1AP->>CUCP: on_e1_release_request_received()
    E1AP->>CUUP: E1 Release Response
```

### Bearer Context Management

Procedures that create, modify, and release PDCP entities and GTP-U tunnels on the CU-UP for a given UE, and the
notifications the CU-UP raises about them.

| Procedure                              | File                                                                    | 3GPP reference          |
| -------------------------------------- | ----------------------------------------------------------------------- | ----------------------- |
| Bearer Context Setup                   | `bearer_context_setup_procedure.cpp`                                    | TS 37.483 section 8.3.1 |
| Bearer Context Modification            | `bearer_context_modification_procedure.cpp`                             | TS 37.483 section 8.3.2 |
| Bearer Context Release                 | `bearer_context_release_procedure.cpp`                                  | TS 37.483 section 8.3.4 |
| Bearer Context Release Request         | `e1ap_cu_cp_impl.cpp` (`handle_bearer_context_release_request`)         | TS 37.483 section 8.3.5 |
| Bearer Context Inactivity Notification | `e1ap_cu_cp_impl.cpp` (`handle_bearer_context_inactivity_notification`) | TS 37.483 section 8.3.6 |
| DL Data Notification                   | `e1ap_cu_cp_impl.cpp` (`handle_dl_data_notification`)                   | TS 37.483 section 8.3.7 |

#### Bearer Context Setup

Establishes bearer contexts (PDCP + GTP-U tunnels) on the CU-UP for a UE's PDU sessions (TS 37.483 section 8.3.1). The
layer allocates a gNB-CU-CP UE E1AP ID and creates the E1AP UE context before it sends the request. It stores the
gNB-CU-UP UE E1AP ID from the response or the failure. A failure or a timeout gives an unsuccessful result to the CU-CP.

At a handover target, the request also asks the CU-UP for DL data forwarding tunnels (TS 37.483 section 9.3.2.5). A DRB
gets its own tunnel when a direct forwarding path to the source exists and the DRB carries the same QoS flows as at the
source. The other QoS flows that the source proposes for forwarding share one tunnel per PDU session. When a direct path
exists, the request also includes the Direct Forwarding Path Availability IE (TS 37.483 section 9.3.1.98). An Xn
handover always has a direct path.

The CU-UP allocates a GTP-U endpoint for each forwarding tunnel and reports it in the response. The CU-CP sends these
endpoints to the source node over NG or over Xn.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUCP->>E1AP: handle_bearer_context_setup_request()
    Note over E1AP: Allocate gNB-CU-CP UE E1AP ID
    E1AP->>CUUP: Bearer Context Setup Request
    Note over CUUP: Create PDCP entities and GTP-U tunnels
    alt Success
        CUUP->>E1AP: Bearer Context Setup Response
    else Failure
        CUUP->>E1AP: Bearer Context Setup Failure
    end
    Note over E1AP: Store gNB-CU-UP UE E1AP ID
    E1AP->>CUCP: Setup result
```

#### Bearer Context Modification

Modifies existing bearer contexts on the CU-UP, for example to add or remove DRBs (TS 37.483 section 8.3.2). A failure,
a timeout or a cancellation gives an unsuccessful result to the CU-CP.

At a handover source, the request that asks for the PDCP SN status also gives the CU-UP the forwarding tunnels that the
target reported (TS 37.483 section 9.3.2.6). A PDU-session-level tunnel comes with the QoS flows to forward over it. A
DRB-level tunnel goes into the DRB item, and the CU-UP forwards the PDCP SDUs of that DRB over it. The source receives
the tunnels over NG or over Xn.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUCP->>E1AP: handle_bearer_context_modification_request()
    E1AP->>CUUP: Bearer Context Modification Request
    Note over CUUP: Modify PDCP entities and GTP-U tunnels
    alt Success
        CUUP->>E1AP: Bearer Context Modification Response
    else Failure
        CUUP->>E1AP: Bearer Context Modification Failure
    end
    E1AP->>CUCP: Modification result
```

#### Bearer Context Release

Releases all bearer contexts of a UE on the CU-UP (TS 37.483 section 8.3.4). The layer removes the E1AP UE context after
the Release Complete and also after a timeout.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUCP->>E1AP: handle_bearer_context_release_command()
    E1AP->>CUUP: Bearer Context Release Command
    Note over CUUP: Release PDCP entities and GTP-U tunnels
    CUUP->>E1AP: Bearer Context Release Complete
    Note over E1AP: Remove the E1AP UE context
```

#### Bearer Context Release Request

Handles a request from the CU-UP to release the bearer context of a UE (TS 37.483 section 8.3.5). The layer sends the
request to the CU-CP on the UE's task scheduler. The CU-CP asks the AMF to release the UE. The CU-CP ignores the request
while a handover runs for the UE.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUUP->>E1AP: Bearer Context Release Request
    Note over E1AP: Find the UE by the gNB-CU-CP UE E1AP ID
    E1AP->>CUCP: on_bearer_context_release_request_received()
    Note over CUCP: Request the UE release from the AMF
```

#### Bearer Context Inactivity Notification

Reports that a UE, some of its PDU sessions or some of its DRBs are inactive (TS 37.483 section 8.3.6). A DRB or PDU
session list counts as UE inactivity only when all entries are inactive. The CU-CP ignores a notification for only a
part of the UE.

For an inactive UE, the CU-CP suspends the UE to RRC Inactive when three conditions are true:

- RRC Inactive is configured.
- The UE supports RRC Inactive.
- The AMF supplied the Core Network Assist Info for RRC Inactive.

Otherwise the CU-CP asks the AMF to release the UE. The CU-CP ignores the notification while a handover runs for the UE,
and when the UE is not RRC connected. This makes sure that a late notification does not start a second transition.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    CUUP->>E1AP: Bearer Context Inactivity Notification
    Note over E1AP: Collect the inactive DRBs or PDU sessions, or the UE-level indication
    E1AP->>CUCP: on_bearer_context_inactivity_notification_received()
    alt RRC Inactive available for this UE
        Note over CUCP: Suspend the UE to RRC Inactive
    else
        Note over CUCP: Request the UE release from the AMF
    end
```

#### DL Data Notification

Reports that DL data arrived for a UE whose bearer context is suspended (TS 37.483 section 8.3.7). The CU-CP gets the
I-RNTI of the UE and starts RAN paging, so that the UE resumes. The CU-CP drops the notification while the RAN paging
timer of the UE runs.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)
    participant CUUP as CU-UP

    Note over CUUP: DL data arrives for a suspended UE
    CUUP->>E1AP: DL Data Notification
    E1AP->>CUCP: on_dl_data_notification_received()
    Note over CUCP: Get the I-RNTI and start RAN paging
```

### UE Context Handling

Functions that keep the E1AP UE contexts in line with the CU-CP UEs. They have no E1AP message.

| Procedure              | File                                            | 3GPP reference |
| ---------------------- | ----------------------------------------------- | -------------- |
| UE Context Transfer    | `e1ap_cu_cp_impl.cpp` (`update_ue_context`)     | -              |
| UE Task Cancellation   | `e1ap_cu_cp_impl.cpp` (`cancel_ue_tasks`)       | -              |
| Bearer Context Removal | `e1ap_cu_cp_impl.cpp` (`remove_bearer_context`) | -              |

#### UE Context Transfer

Moves the E1AP UE context from an old UE index to a new UE index. The CU-CP uses it when a new UE takes over the context
of an old UE, in reestablishment and in intra-CU handover. The E1AP UE IDs stay the same, so the CU-UP keeps the bearer
context.

#### UE Task Cancellation

Stops the bearer context event sources of a UE. A procedure that waits for a Setup, Modification or Release response
then ends with an unsuccessful result.

#### Bearer Context Removal

Removes the E1AP UE context of a UE without a message to the CU-UP. The CU-CP UE removal routine calls it.

### Lifecycle Management

| Procedure | File                      | 3GPP reference |
| --------- | ------------------------- | -------------- |
| E1AP Stop | `e1ap_stop_procedure.cpp` | -              |

#### E1AP Stop

Runs when the CU-CP removes a CU-UP. There is no 3GPP procedure for it. The procedure prevents running coroutines from
waiting for a CU-UP connection that goes away.

The procedure cancels the bearer context transactions of all UEs on the CU-UP. Then it notifies the CU-CP about the loss
of transaction information for these UEs. The CU-CP starts the UE transaction info release routine, which resets and
removes these UEs. At the end the procedure stops the non-UE-associated transactions, for example E1 Reset. The affected
procedures return failure.

```mermaid
sequenceDiagram
    participant CUCP as CU-CP
    participant E1AP as E1AP (CU-CP)

    CUCP->>E1AP: stop()
    Note over E1AP: Cancel the bearer context transactions of all UEs
    E1AP->>CUCP: on_transaction_info_loss()
    Note over CUCP: Run the UE transaction info release routine
    Note over E1AP: Stop the non-UE-associated transactions
```
