# SRB PDCP

The SRB PDCP component owns the PDCP entities (TS 38.323) of SRB1 and SRB2 for one UE. The DU Processor holds one
`srb_pdcp_ue_context` per UE and removes it through `pdcp_ue_context_removal_handler`. The RRC UE creates the SRB
entities through `create_srb()`. Each `srb_pdcp_entry` owns the `pdcp_entity` of one SRB. The entities run inline: the
TX path returns the protected PDU to the RRC UE in the same call, and the RX path delivers the RRC SDUs in the same
call.

- The RRC UE configures ciphering and integrity protection separately for TX and RX. At the Security Mode Command, it
  enables TX integrity and sets RX integrity to `smc_transition`, which also accepts a zero MAC-I. After the Security
  Mode Complete, it enables integrity and ciphering in both directions.
- RRC Resume reestablishes the entities with the keys of the new cell (`reestablish()`).
- An RX error (integrity failure, protocol failure or maximum COUNT) makes the context ask the RRC UE to request a UE
  release. A TX error returns the cause in the `pdcp_tx_result`.

The public contract towards the RRC UE is expressed through two interfaces in `include/ocudu/rrc/rrc_ue.h`:

- `rrc_ue_srb_pdcp_manager` (per UE, implemented by `srb_pdcp_ue_context`) for the SRB lifecycle: `create_srb()`,
  `has_srb()` and `get_srb_ids()`.
- `rrc_ue_pdcp_notifier` (per SRB, implemented by `srb_pdcp_entry`) for the data path and security: `on_new_pdu()`,
  `enable_tx_security()`, `enable_rx_security()` and `reestablish()`.

F1AP connects through `f1ap_pdcp_ul_dcch_adapter` in `lib/cu_cp/adapters/pdcp_adapters.h`. The procedures that create
the SRBs and configure security are in the [DU Processor](../du_processor/README.md) and
[RRC UE](../../rrc/ue/README.md) READMEs.

---

## Data Paths

### Uplink: F1AP to PDCP to RRC

F1AP delivers the protected UL-DCCH PDUs of SRB1 and SRB2. `f1ap_pdcp_ul_dcch_adapter` passes them to
`srb_pdcp_ue_context::handle_ul_dcch_pdu()`, which feeds the PDCP RX entity of the SRB. After deciphering and integrity
verification, the context delivers each RRC SDU to the RRC UE through `rrc_ul_pdu_handler`.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant PDCP as SRB PDCP
        participant RRC as RRC UE
    end

    DU->>F1AP: UL RRC Message Transfer (SRB1/SRB2)
    F1AP->>PDCP: on_ul_dcch_pdu()
    Note over PDCP: Decipher and verify integrity
    alt PDCP RX error
        PDCP->>RRC: Request UE release
    else Success
        PDCP->>RRC: handle_ul_dcch_pdu(srb_id, sdu, integrity_verified)
        Note over RRC: Handle the RRC message
    end
```

### Downlink: RRC to PDCP to F1AP

The RRC UE gets the notifier of the SRB through `rrc_ue_context_t::get_pdcp_notifier()` and calls
`rrc_ue_pdcp_notifier::on_new_pdu()`. The PDCP TX entity ciphers and integrity-protects the PDU and returns it in a
`pdcp_tx_result`. The RRC UE then sends the protected PDU to F1AP.

```mermaid
sequenceDiagram
    participant DU
    box CU-CP
        participant F1AP as F1AP (CU)
        participant PDCP as SRB PDCP
        participant RRC as RRC UE
    end

    Note over RRC: Build the DL RRC message
    RRC->>PDCP: on_new_pdu(rrc_pdu)
    Note over PDCP: Cipher and integrity-protect
    PDCP-->>RRC: pdcp_tx_result (protected PDU)
    RRC->>F1AP: handle_dl_rrc_message_transfer()
    F1AP->>DU: DL RRC Message Transfer
```
