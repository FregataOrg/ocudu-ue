# CU-CP Controller

The CU-CP Controller owns the connection managers of the CU-CP: one each for the AMFs, the DUs, the CU-UPs and the Xn-C
peers. It decides whether the CU-CP can serve a new UE, and it selects the AMF of a UE. The CU-CP connects to one or
more AMFs, one NGAP instance each. It runs NG Setup towards every AMF at startup and reconnects an AMF on its own after
an N2 loss. The external connections enter through `get_f1c_handler()`, `get_e1_handler()` and `get_xnc_handler()`.

- A DU or CU-UP TNL connection is refused when `max_nof_dus` or `max_nof_cu_ups` is reached. Each accepted connection
  gets a DU Processor or a CU-UP Processor. A closed connection removes it.
- The CU-CP accepts a DU even when no AMF is connected. A cell stays deactivated until an AMF that serves one of its
  PLMNs connects (`get_connected_plmns()`).
- A new UE needs at least one connected AMF and at least one connected CU-UP (`request_ue_setup()`).
- The Xn-C manager connects to each configured peer through its gateway and starts XN Setup. After a connection loss it
  creates a new XNAP instance and reconnects after `reconnect_timer`. In `no_connection_init` mode it only accepts
  inbound connections.

The public contract is expressed through `include/ocudu/cu_cp/cu_cp.h`.

---

## Procedures

| Procedure            | File                                                                                 | 3GPP reference                                      |
| -------------------- | ------------------------------------------------------------------------------------ | --------------------------------------------------- |
| AMF Connection Setup | `routines/amf_connection_setup_routine.cpp` (driven by `amf_connection_manager.cpp`) | TS 38.413 section 8.7.1                             |
| AMF Connection Loss  | `routines/amf_connection_loss_routine.cpp`                                           | -                                                   |
| AMF Reconnection     | `routines/amf_reconnection_routine.cpp` (driven by `amf_connection_manager.cpp`)     | TS 38.413 section 8.7.1                             |
| AMF Selection        | `amf_selector.cpp`                                                                   | TS 38.300 section 16.3.4.2, TS 38.413 section 8.7.7 |

### AMF Connection Setup

At startup the controller sets up the N2 TNL association to each AMF in turn and runs NG Setup (TS 38.413 section
8.7.1). CU-CP startup waits for this first attempt only. When an AMF rejects the CU-CP or cannot be reached, the
controller releases the TNL association and starts the AMF Reconnection for every AMF that is not connected.

```mermaid
sequenceDiagram
    box CU-CP
        participant Ctrl as CU-CP Controller
        participant NGAP
    end
    participant AMF

    Note over Ctrl: CU-CP started
    loop Each AMF
        Ctrl->>NGAP: handle_amf_tnl_connection_request()
        NGAP->>AMF: SCTP association setup
        Ctrl->>NGAP: handle_ng_setup_request()
        NGAP->>AMF: NGSetupRequest
        alt Success
            AMF->>NGAP: NGSetupResponse
            Note over Ctrl: Mark the AMF connected
        else Failure
            AMF->>NGAP: NGSetupFailure
            Ctrl->>NGAP: handle_amf_disconnection_request()
            Note over Ctrl: Reconnect unconnected AMFs in the background
        end
    end
```

### AMF Connection Loss

NGAP reports a lost N2 TNL association through `on_n2_disconnection()`. `cu_cp_impl` then starts
`amf_connection_loss_routine`, which runs the steps below. No 3GPP procedure defines this recovery flow.

1. Mark the AMF disconnected.
2. Find the lost PLMNs: the PLMNs of the AMF that no other connected AMF serves.
3. Block new UEs for the lost PLMNs in the UE Manager.
4. Run `cell_deactivation_routine`. It releases the UEs of the AMF with cause "transport resource unavailable". Then it
   deactivates the cells of the lost PLMNs with a gNB-CU Configuration Update (TS 38.473 section 8.2.5).
5. Start the AMF Reconnection.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant CUCPP as CU-CP
        participant Ctrl as CU-CP Controller
        participant NGAP
    end
    participant AMF

    Note over NGAP,AMF: N2 TNL association lost
    NGAP->>CUCPP: on_n2_disconnection()
    Note over CUCPP: Start amf_connection_loss_routine
    CUCPP->>Ctrl: handle_amf_connection_loss()
    Note over Ctrl: Mark the AMF disconnected
    Note over CUCPP: Block new UEs for the lost PLMNs
    Note over CUCPP: Release the UEs of the AMF
    CUCPP->>DU: gNB-CU Configuration Update (cells to deactivate)
    DU->>CUCPP: gNB-CU Configuration Update Acknowledge
    CUCPP->>Ctrl: reconnect_to_amf()
    Note over Ctrl: Start the AMF Reconnection
```

### AMF Reconnection

The controller waits for the retry time and then sets up the N2 TNL association again. It retries the TNL setup until it
succeeds, and then runs NG Setup (TS 38.413 section 8.7.1). After an NG Setup Failure it waits at least the Time to Wait
of the AMF (TS 38.413 section 8.7.1.3) and starts again. After success, it removes the PLMNs of the AMF from the blocked
list. Then `cu_cp_impl::handle_amf_reconnection()` activates the cells of these PLMNs again and bars the cells that the
operator barred.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant CUCPP as CU-CP
        participant Ctrl as CU-CP Controller
        participant NGAP
    end
    participant AMF

    loop Until NG Setup succeeds
        Note over Ctrl: Wait for the retry time
        Ctrl->>NGAP: handle_amf_tnl_connection_request()
        NGAP->>AMF: SCTP association setup
        Ctrl->>NGAP: handle_ng_setup_request()
        NGAP->>AMF: NGSetupRequest
        AMF->>NGAP: NGSetupResponse or NGSetupFailure
    end
    Note over Ctrl: Unblock the PLMNs of the AMF<br/>Mark the AMF connected
    Ctrl->>CUCPP: handle_amf_reconnection()
    CUCPP->>DU: gNB-CU Configuration Update (cells to activate)
    DU->>CUCPP: gNB-CU Configuration Update Acknowledge
```

### AMF Selection

The `amf_selector` is the NAS Node Selection Function of the CU-CP (TS 38.300 section 16.3.4.2). It uses the state that
each AMF signals over NGAP: served GUAMIs, unavailable GUAMIs, PLMN support list, relative AMF capacity and overload.
The CU-CP uses it at these points:

- At `RRCSetupRequest`, `admit_ue_setup()` rejects the UE if the overload of every connected AMF rejects the
  establishment cause (TS 38.413 section 8.7.7).
- At `RRCSetupComplete`, `select_amf()` selects a connected AMF of the selected PLMN. It prefers, in this order, the AMF
  of the registered GUAMI, the AMF of the 5G-S-TMSI, an AMF of the AMF Set of the UE, and any AMF that supports the
  requested S-NSSAIs. Within a rule it picks an AMF at random, weighted by the relative AMF capacity.
- At RRC Resume, `request_ue_resume()` rejects the UE if the overload of its AMF rejects the resume cause.
- For a UE that arrives by Xn handover or by UE context retrieval, `select_amf_for_guami()` selects the AMF of the GUAMI
  or another AMF of its AMF Set.
- For a Reroute NAS Request (TS 38.413 section 8.6.5), `select_amf_for_amf_set()` selects another AMF of the indicated
  AMF Set.
