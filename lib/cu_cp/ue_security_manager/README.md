# UE Security Manager

The UE Security Manager holds the AS security context of one UE: K_gNB, the NCC, the UE security capabilities, the
selected AS algorithms and the AS keys. Each `cu_cp_ue_impl` has one instance. The manager selects the AS ciphering and
integrity algorithms: for each one, it takes the algorithm with the highest priority in the CU-CP preference list that
the UE supports (TS 33.501 section 6.7.3.0). It derives the RRC and UP keys from K_gNB with the key derivation function
of TS 33.501 Annex A.8. The RRC UE reads the RRC keys, truncated to 128 bits (`get_rrc_128_as_config()`), to protect the
SRBs. The CU-CP routines read the UP keys (`get_up_as_config()`) and send them to the CU-UP in the E1AP bearer context
requests.

The security context has three states: `not_enabled`, `partially_enabled` and `fully_enabled`. `init_security_context()`
sets it to `partially_enabled`. After the Security Mode Complete, `finalize_security_context()` sets it to
`fully_enabled`. NGAP drops a PDU Session Resource Setup Request when `is_security_enabled()` returns false.

The public contract is the `ue_security_manager` class (`ue_security_manager_impl.h`). The security context types
(`security_context`, `sec_as_config`, `sec_128_as_config`) are in `include/ocudu/security/security.h`. RRC and NGAP
reach the manager through the per-UE adapters in `lib/cu_cp/adapters/`.

---

## Key Derivation

### Initial Security Activation

The Initial Context Setup Request from the AMF carries the security context of the UE (TS 38.413 section 8.3.1).
`initial_context_setup_routine` initializes the manager, starts the Security Mode Command and finalizes the context when
the UE answers.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant ICS as Initial Context Setup Routine
        participant SecMgr as UE Security Manager
        participant NGAP
    end
    participant AMF

    AMF->>NGAP: InitialContextSetupRequest
    NGAP->>ICS: Start the routine
    ICS->>SecMgr: init_security_context(security_context)
    Note over SecMgr: Store K_gNB, NCC and UE capabilities<br/>Select the AS algorithms<br/>Derive the RRC and UP keys
    alt No common algorithm
        SecMgr-->>ICS: false
        ICS->>NGAP: Initial Context Setup Failure
        NGAP->>AMF: InitialContextSetupFailure
    else Algorithms selected
        ICS->>RRC: get_security_mode_command_context()
        RRC->>SecMgr: get_rrc_128_as_config()
        Note over RRC: Enable SRB1 integrity
        ICS->>DU: UE Context Setup Request (SecurityModeCommand)
        DU->>UE: SecurityModeCommand
        UE->>DU: SecurityModeComplete
        DU->>RRC: UL RRC Message Transfer
        Note over RRC: Enable SRB1 integrity and ciphering
        ICS->>SecMgr: finalize_security_context()
        Note over SecMgr: Set the state to fully enabled
    end
```

### Horizontal Key Derivation

`perform_horizontal_key_derivation()` derives `K_NG-RAN*` from the current K_gNB, the PCI and the SSB ARFCN of the
target cell (TS 33.501 Annex A.11). `K_NG-RAN*` becomes the new K_gNB, and the manager derives new AS keys from it. The
NCC stays the same. The manager runs the derivation in these cases:

- intra-CU handover: the RRC UE of the target copies the context of the source UE and derives the key for the target
  cell (TS 33.501 section 6.9.2.3.1)
- RRC Reestablishment (TS 33.501 section 6.11)
- RRC Resume
- NG handover target: the derivation uses the key from the AMF (TS 33.501 section 6.9.2.3.3)

```mermaid
sequenceDiagram
    box CU-CP
        participant RRC as RRC UE
        participant SecMgr as UE Security Manager
    end

    RRC->>SecMgr: perform_horizontal_key_derivation(pci, ssb_arfcn)
    Note over SecMgr: Derive K_NG-RAN* and use it as K_gNB<br/>Derive the RRC and UP keys
    RRC->>SecMgr: get_rrc_128_as_config()
    Note over RRC: Configure the SRB PDCP entities with the new keys
```

### Inter-CU Handover and Context Retrieval

The manager also handles these cases:

- Xn handover source: `get_handover_security_context()` derives `K_NG-RAN*` for the target cell on a copy of the
  context. The key of the UE stays the same. The XnAP Handover Request carries the result (TS 33.501 section 6.9.2.3.2).
- Inter-CU handover target: `init_handover_security_context()` selects the algorithms, derives the keys and sets the
  state to `fully_enabled` at once. The Handover Command tells the UE the algorithms, so no Security Mode Command
  follows. On Xn, the received `K_NG-RAN*` is the K_gNB.
- UE context retrieval: `init_retrieved_security_context()` takes the `K_NG-RAN*` that the peer derived. It keeps the
  algorithms that the peer signals and selects new ones only when the peer signals none.
