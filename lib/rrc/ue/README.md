# RRC UE Layer

The RRC UE layer implements the per-UE Radio Resource Control state machine of TS 38.331. Each UE has an `rrc_ue_impl`
that owns the RRC context of the UE and its SRBs. The RRC UE encodes and decodes the DL/UL-CCCH and DL/UL-DCCH messages
of the UE. It moves the UE between the idle and connected states. The CU-CP UE manager sets the inactive state when the
CU-CP suspends the UE.

The public contract of the layer is expressed through the interfaces in `include/ocudu/rrc/rrc_ue.h`. Other layers call
the RRC UE through `rrc_ul_pdu_handler` (UL PDUs), `rrc_ngap_message_handler` (NGAP) and
`rrc_ue_control_message_handler` (CU-CP requests). The RRC UE sends its output through these notifiers:

- `rrc_pdu_f1ap_notifier`: DL RRC PDUs to F1AP.
- `rrc_ue_ngap_notifier`: NAS PDUs and user location info to NGAP.
- `rrc_ue_context_update_notifier`: UE context events to the CU-CP.
- `rrc_ue_cu_cp_ue_notifier`: security keys, timers and task scheduling of the CU-CP UE.
- `rrc_ue_measurement_notifier`: measurement configuration and measurement results to the Cell Measurement Manager.
- `rrc_ue_event_notifier`: RRC connection metrics.

SRB PDCP entities reside outside RRC in the [SRB PDCP](../../cu_cp/pdcp/README.md) component. At UE creation time an
`rrc_ue_srb_pdcp_manager` reference is injected into the RRC UE context for SRB lifecycle management (`create_srb`,
`has_srb`, `get_srb_ids`). To send a DL-DCCH message, the RRC UE gets the `rrc_ue_pdcp_notifier` of the SRB with
`rrc_ue_context_t::get_pdcp_notifier()`. PDCP protects the PDU in `on_new_pdu()`, and the RRC UE sends the result to
F1AP.

The procedures in [`procedures/`](procedures/) are coroutines. Each procedure creates an RRC transaction, sends a DL
message and waits for the response with the same RRC transaction ID. The wait time is the timer that each section names,
plus a guard time (`rrc_procedure_guard_time_ms`).

---

## Procedures

### Connection Control

Procedures that set up, restore and release the RRC connection.

| Procedure           | File                                                         | 3GPP reference           |
| ------------------- | ------------------------------------------------------------ | ------------------------ |
| RRC Setup           | `rrc_setup_procedure.cpp`                                    | TS 38.331 section 5.3.3  |
| RRC Reject          | `rrc_ue_message_handlers.cpp` (`get_rrc_ue_release_context`) | TS 38.331 section 5.3.15 |
| RRC Reestablishment | `rrc_reestablishment_procedure.cpp`                          | TS 38.331 section 5.3.7  |
| RRC Resume          | `rrc_resume_procedure.cpp`                                   | TS 38.331 section 5.3.13 |
| RRC Release         | `rrc_ue_message_handlers.cpp` (`get_rrc_ue_release_context`) | TS 38.331 section 5.3.8  |

#### RRC Setup

Establishes the initial RRC connection (TS 38.331 section 5.3.3). Before the procedure starts, the RRC UE asks the CU-CP
to admit the UE (`on_ue_setup_request`). The CU-CP can refuse the UE, for example when every AMF is overloaded. The RRC
UE also checks that the DU sent a DU to CU RRC container. If a check fails, the UE gets an [RRC Reject](#rrc-reject).

The procedure creates SRB1 and sends the `RRCSetup` with the cell group configuration of the DU. The wait time is T300.
The RRC UE then checks the selected PLMN and gives the CU-CP the data for the AMF selection: PLMN, S-NSSAIs, 5G-S-TMSI
and registered AMF. When no AMF accepts the UE, the RRC UE asks for a UE release. On success the RRC UE sends the NAS
PDU to NGAP for the Initial UE Message. For the full cross-layer flow see the
[CU-CP message flows](../../cu_cp/README.md#rrc-setup).

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant PDCP as SRB PDCP<br/>(DU Processor)
    participant CUCPP as CU-CP
    participant Metrics
    participant NGAP

    UE->>RRC: RRCSetupRequest (UL-CCCH)
    RRC->>CUCPP: on_ue_setup_request()
    Note over CUCPP: Admit the UE
    RRC->>PDCP: create_srb(SRB1)
    Note over PDCP: Create PDCP entity for SRB1
    RRC->>UE: RRCSetup (DL-CCCH)
    alt RRCSetupComplete received
        UE->>RRC: RRCSetupComplete (UL-DCCH)
        Note over RRC: Check the selected PLMN
        RRC->>CUCPP: on_ue_setup_complete_received()
        Note over CUCPP: Select an AMF
        Note over RRC: UE state becomes connected
        RRC->>Metrics: on_successful_rrc_connection_establishment()
        RRC->>NGAP: on_initial_ue_message()
        Note over NGAP: Send the NAS PDU and location info to the AMF
    else T300 expires
        RRC->>Metrics: on_failed_rrc_connection_establishment()
        Note over RRC: Request UE release
    end
```

#### RRC Reject

Rejects a UE that has no SRB yet (TS 38.331 section 5.3.15). The RRC UE asks for a UE release when the CU-CP does not
admit an `RRCSetupRequest`, when the DU sends no DU to CU RRC container, or when it cannot decode the UL-CCCH message.
During the release, the CU-CP gets the PDU from `get_rrc_ue_release_context`. For a UE without SRBs, this PDU is an
`RRCReject` on SRB0. The `RRCReject` always includes the configured waitTime (`rrc_reject_wait_time`). The CU-CP sends
it in the F1AP UE Context Release Command.

#### RRC Reestablishment

Restores the RRC connection after a radio link failure or a handover failure (TS 38.331 section 5.3.7). The RRC UE asks
the CU-CP for the old UE context by the old C-RNTI and PCI. It accepts the reestablishment of a local old UE only when
all these conditions are true:

- The configuration does not force the fallback (`force_reestablishment_fallback`).
- The reestablishment cause is not reconfigurationFailure.
- No other reestablishment runs for the old UE.
- The old UE has SRB2 and a DRB.
- The old UE has an AS security context, and the ShortMAC-I is valid.

If a condition is false, the procedure falls back to RRC Setup (TS 38.331 section 5.3.3.4). After the fallback the CU-CP
releases an old UE that does not have SRB2 and a DRB.

If no local old UE context exists, the CU-CP retrieves the context over Xn from the peer node that served the UE (TS
38.423 section 8.2.4). When SIB1 gives T301, the retrieval uses at most half of T301. The fallback can then still reach
the UE before T301 expires. If the retrieval fails, the procedure falls back to RRC Setup.

For a local old UE, the CU-CP moves the old UE context to the new UE. The RRC UE copies the UE capabilities, the UP
context and the location measurement information of the old UE. It derives new keys with horizontal key derivation. For
a retrieved context, the RRC UE stores the UE capabilities from the RRC container of the peer. It takes over the KgNB\*
that the peer derived for this cell (TS 33.501 section 6.11). If the transfer fails on either path, the procedure falls
back to RRC Setup.

The RRC UE creates SRB1 with integrity protection and sends the `RRCReestablishment`. It switches on ciphering for SRB1
after this message, because the UE ciphers the `RRCReestablishmentComplete`. The wait time is T311. After the complete,
the CU-CP updates the bearers at the CU-UP, the DU and the UE. If this fails, the RRC UE asks for the release of the new
UE. When the procedure ends, the CU-CP removes the local old UE. This also happens after a timeout.

A missing DU to CU RRC container gives an [RRC Reject](#rrc-reject) for the new UE and a release of the old UE.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant PDCP as SRB PDCP<br/>(DU Processor)
    participant CUCPPue as CU-CP UE
    participant CUCPP as CU-CP

    UE->>RRC: RRCReestablishmentRequest (UL-CCCH)
    RRC->>CUCPP: on_rrc_reestablishment_request()
    Note over CUCPP: Find the old UE by C-RNTI and PCI
    Note over RRC: Fall back to RRC Setup on rejection or failure
    alt Local old UE accepted
        Note over RRC: Verify the ShortMAC-I
        RRC->>CUCPP: on_ue_transfer_required()
        Note over CUCPP: Move the old UE context to the new UE
        RRC->>CUCPP: on_up_context_setup_required()
        RRC->>CUCPPue: update_security_context()
        RRC->>CUCPPue: perform_horizontal_key_derivation()
    else No local old UE
        RRC->>CUCPP: on_ue_context_retrieval_required()
        Note over CUCPP: Retrieve the UE context over Xn
        RRC->>CUCPPue: init_retrieved_security_context()
    end
    RRC->>PDCP: create_srb(SRB1)
    Note over PDCP: Integrity protection on
    RRC->>UE: RRCReestablishment (DL-DCCH SRB1)
    RRC->>PDCP: enable_tx_security(), enable_rx_security()
    Note over PDCP: Ciphering on
    UE->>RRC: RRCReestablishmentComplete
    Note over RRC: UE state becomes connected
    RRC->>CUCPP: on_rrc_reestablishment_context_modification_required()
    Note over CUCPP: Update the bearers at the CU-UP, the DU and the UE
    RRC->>CUCPP: on_rrc_reestablishment_complete()
    Note over CUCPP: Remove the local old UE
```

#### RRC Resume

Resumes a UE from RRC Inactive (TS 38.331 section 5.3.13). Before the procedure starts, the RRC UE checks the
`RRCResumeRequest`:

- A missing DU to CU RRC container gives an [RRC Reject](#rrc-reject).
- When this node holds no context for the I-RNTI, or the configuration forces the fallback (`force_resume_fallback`),
  the RRC UE runs RRC Setup.
- When a peer node allocated the I-RNTI, the procedure retrieves the context over Xn (TS 38.423 section 8.2.4). An RNA
  update with such an I-RNTI runs RRC Setup.

For a local context, the RRC UE verifies the ResumeMAC-I. It derives new keys with horizontal key derivation and
re-establishes all SRBs. It does this also for an invalid ResumeMAC-I, because the UE has already refreshed its keys. An
invalid ResumeMAC-I or a missing AS security context gives a UE release.

For a retrieved context, the peer verifies the ResumeMAC-I. When SIB1 gives T319, the retrieval uses at most half of
T319. The RRC UE stores the UE capabilities, takes over the KgNB\* of the peer and creates SRB1 with integrity
protection. A failed retrieval falls back to RRC Setup (TS 38.331 section 5.3.3.4).

Then the CU-CP restores the UE context at the DU and the CU-UP. If this fails, the RRC UE asks for a UE release. For an
RNA update the procedure ends here, and the CU-CP releases the UE back to RRC Inactive. Otherwise the RRC UE creates the
other SRBs of a retrieved context and sends the `RRCResume`. The wait time is T319, or T311 when the cell does not
report T319.

After the complete, the CU-CP switches the DL path of a retrieved context from the peer to this node. If the path switch
fails, the RRC UE asks for a UE release. Last, the RRC UE sends the NAS PDUs that arrived while the UE was inactive.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant CUCPPue as CU-CP UE
    participant CUCPP as CU-CP
    participant Metrics

    UE->>RRC: RRCResumeRequest (UL-CCCH)
    alt Local context
        Note over RRC: Verify the ResumeMAC-I
        RRC->>CUCPPue: perform_horizontal_key_derivation()
        Note over RRC: Re-establish all SRBs with the new keys
    else Peer I-RNTI
        RRC->>CUCPP: on_ue_context_retrieval_required()
        Note over CUCPP: Retrieve the UE context over Xn
        RRC->>CUCPPue: init_retrieved_security_context()
        Note over RRC: Create SRB1
    end
    RRC->>CUCPP: on_rrc_resume_request()
    Note over CUCPP: Restore the UE context at the DU and the CU-UP
    alt RNA update
        Note over CUCPP: Release the UE back to RRC Inactive
    else Resume
        RRC->>UE: RRCResume (DL-DCCH SRB1)
        UE->>RRC: RRCResumeComplete
        Note over RRC: UE state becomes connected
        RRC->>Metrics: on_successful_rrc_connection_resume()
        opt Retrieved context
            RRC->>CUCPP: on_retrieved_context_path_switch_required()
            Note over CUCPP: Switch the DL path to this node
        end
        RRC->>UE: DLInformationTransfer [stored NAS PDUs]
    end
```

#### RRC Release

Packs the `RRCRelease` that moves the UE to RRC Idle, or to RRC Inactive with a `suspendConfig` (TS 38.331 section
5.3.8). The `suspendConfig` carries the full and short I-RNTI, the RAN paging cycle, the NCC, the RAN notification area
and T380. The `RRCRelease` can also carry a waitTime and an NR redirectedCarrierInfo.

The RRC UE only packs the PDU on SRB1 and returns it with the user location info. The CU-CP sends the PDU in the F1AP UE
Context Release Command. A UE without SRBs gets an [RRC Reject](#rrc-reject) instead.

### Security and Capabilities

| Procedure                | File                                                                                                          | 3GPP reference          |
| ------------------------ | ------------------------------------------------------------------------------------------------------------- | ----------------------- |
| Security Mode Command    | `rrc_ue_message_handlers.cpp` (`get_security_mode_command_context`, `handle_security_mode_complete_expected`) | TS 38.331 section 5.3.4 |
| UL-DCCH Protection Check | `rrc_ue_message_handlers.cpp` (`handle_pdu`)                                                                  | TS 38.331 Annex B.1     |
| UE Capability Transfer   | `rrc_ue_capability_transfer_procedure.cpp`                                                                    | TS 38.331 section 5.6.1 |

#### Security Mode Command

Activates AS security on SRB1 (TS 38.331 section 5.3.4). The Initial Context Setup routine runs the exchange in two
steps.

First, `get_security_mode_command_context` switches on integrity protection for SRB1 and leaves ciphering off. The RX
side uses the SMC transition mode. The RRC UE packs the `SecurityModeCommand` with the algorithms that the
[UE Security Manager](../../cu_cp/ue_security_manager/README.md) selected. The CU-CP sends the PDU in the F1AP UE
Context Setup Request.

Second, `handle_security_mode_complete_expected` waits for the response for the guard time. On `SecurityModeComplete`
the RRC UE switches on integrity protection and ciphering in both directions. Then the CU-CP finalizes the security
context. A `SecurityModeFailure` or a timeout makes the Initial Context Setup fail.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant PDCP as SRB PDCP<br/>(DU Processor)
    participant CUCPP as CU-CP

    CUCPP->>RRC: get_security_mode_command_context()
    RRC->>PDCP: enable_tx_security(), enable_rx_security()
    Note over PDCP: Integrity protection on, ciphering off
    RRC->>CUCPP: SecurityModeCommand PDU and transaction ID
    Note over CUCPP: Send the PDU in the F1AP UE Context Setup Request
    CUCPP->>RRC: handle_security_mode_complete_expected()
    alt SecurityModeComplete
        UE->>RRC: SecurityModeComplete (UL-DCCH SRB1)
        RRC->>PDCP: enable_tx_security(), enable_rx_security()
        Note over PDCP: Integrity protection and ciphering on
        RRC->>CUCPP: Success
        Note over CUCPP: Finalize the security context
    else SecurityModeFailure or timeout
        RRC->>CUCPP: Failure
    end
```

#### UL-DCCH Protection Check

Checks the integrity protection of each UL-DCCH message against TS 38.331 Annex B.1. PDCP reports whether the integrity
check passed. These messages must be integrity protected: `SecurityModeComplete`, `RRCReestablishmentComplete`,
`RRCResumeComplete`, `MeasurementReport`, `LocationMeasurementIndication` and `UEInformationResponse`. A
`SecurityModeFailure` must not be integrity protected. For a message that breaks this rule, the RRC UE asks for a UE
release. For an unprotected `SecurityModeComplete` it also cancels the waiting transaction.

#### UE Capability Transfer

Gets the radio access capabilities of the UE (TS 38.331 section 5.6.1). The Initial Context Setup routine runs it when
the AMF sends no UE Radio Capability. The procedure ends at once when the RRC UE already has the capabilities. The
`UECapabilityEnquiry` asks for the NR capabilities and filters them by the bands of the cell. The wait time is the guard
time. The RRC UE stores the capability container list and parses the NR capabilities. After the transfer, the CU-CP
sends the capabilities to the AMF in the UE Radio Capability Info Indication (TS 38.413 section 8.14.1). The RRC UE
packs them for this message (`get_packed_ue_radio_access_cap_info`).

When the AMF sends the UE Radio Capability, the RRC UE stores and parses it (`store_ue_capabilities`). The UE capability
transfer is then not necessary.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE

    Note over RRC: Triggered by CU-CP during Initial Context Setup
    RRC->>UE: UECapabilityEnquiry (DL-DCCH SRB1)
    UE->>RRC: UECapabilityInformation
    Note over RRC: Store the containers and parse the NR capabilities
```

### Reconfiguration and Measurements

| Procedure                       | File                                                                             | 3GPP reference           |
| ------------------------------- | -------------------------------------------------------------------------------- | ------------------------ |
| RRC Reconfiguration             | `rrc_reconfiguration_procedure.cpp`                                              | TS 38.331 section 5.3.5  |
| Measurement Configuration       | `rrc_ue_message_handlers.cpp` (`generate_meas_config`, `get_packed_meas_config`) | TS 38.331 section 5.5.2  |
| Measurement Reporting           | `rrc_ue_message_handlers.cpp` (`handle_measurement_report`)                      | TS 38.331 section 5.5.5  |
| Location Measurement Indication | `rrc_ue_message_handlers.cpp` (`handle_location_measurement_indication`)         | TS 38.331 section 5.5.6  |
| UE Information                  | `rrc_ue_information_procedure.cpp`                                               | TS 38.331 section 5.7.10 |

#### RRC Reconfiguration

Changes the radio configuration of a connected UE (TS 38.331 section 5.3.5). The CU-CP uses it to add, change or release
SRBs and DRBs, to update the measurement configuration and gaps, and to remove conditional handover candidates. The
procedure fails at once when the UE is not connected. It creates any new SRBs first, then sends the `RRCReconfiguration`
on SRB1. The wait time is T311. A timeout or a cancellation gives an unsuccessful result to the caller.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant PDCP as SRB PDCP<br/>(DU Processor)
    participant CUCPP as CU-CP

    CUCPP->>RRC: handle_rrc_reconfiguration_request()
    opt New SRBs requested
        RRC->>PDCP: create_srb()
        Note over PDCP: Create PDCP entity for the new SRB
    end
    RRC->>UE: RRCReconfiguration (DL-DCCH SRB1)
    UE->>RRC: RRCReconfigurationComplete
    RRC->>CUCPP: Reconfiguration result
```

#### Measurement Configuration

Gets the measurement configuration of the UE from the
[Cell Measurement Manager](../../cu_cp/cell_meas_manager/README.md) (TS 38.331 section 5.5.2). The RRC UE stores the
configuration and finds the measurement object of the serving cell by the SSB frequency. The CU-CP sends this object ID
to the DU. A configuration that only removes entries leaves the UE without a stored configuration. For conditional
handover, the RRC UE asks for a configuration with conditional triggers for the candidate PCIs. It does not store this
configuration.

#### Measurement Reporting

Decodes a `MeasurementReport` and gives the results to the Cell Measurement Manager, which decides whether a handover is
necessary (TS 38.331 section 5.5.5). When the report carries a coarse UE location, the RRC UE stores it first, as for
[UE Information](#ue-information).

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant CellMeas as Cell Meas Manager

    UE->>RRC: MeasurementReport (UL-DCCH)
    Note over RRC: Decode the serving and neighbor cell results
    RRC->>CellMeas: on_measurement_report()
    Note over CellMeas: Compare the neighbor and serving cells
```

#### Location Measurement Indication

Handles the start and the stop of location measurements by the UE (TS 38.331 section 5.5.6). For a setup, the RRC UE
stores the packed measurement information. For a release, it deletes the stored information. Then it notifies the CU-CP,
which sends the location measurement info to the DU. When the DU returns a measurement gap configuration, the CU-CP
sends it to the UE with an RRC Reconfiguration. The stored information moves with the UE on reestablishment and
handover.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant CUCPP as CU-CP

    UE->>RRC: LocationMeasurementIndication (UL-DCCH)
    Note over RRC: Store or delete the location measurement info
    RRC->>CUCPP: on_location_measurement_indication()
    Note over CUCPP: Update the DU and send the new gaps to the UE
```

#### UE Information

Asks the UE for its coarse location (TS 38.331 section 5.7.10). The RRC UE uses it only in a cell with an NTN band and a
location mapping. The request starts in these cases: at the end of a PDU session setup, after a reestablishment, after a
resume with a retrieved context, and at a handover target. The procedure runs only when the UE is connected and AS
security is fully active. The wait time is the guard time.

The RRC UE stores the coarse location from the `UEInformationResponse`. When the position changes, it notifies the
CU-CP. The RRC UE derives the UE location TAC and the Mapped Cell ID from the stored position. It adds them to the user
location info for NGAP.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant CUCPP as CU-CP

    RRC->>UE: UEInformationRequest [coarseLocationRequest]
    UE->>RRC: UEInformationResponse [coarseLocationInfo]
    Note over RRC: Store the coarse location
    opt Position changed
        RRC->>CUCPP: on_ue_location_update()
    end
```

### Mobility

| Procedure                   | File                                                                                                                               | 3GPP reference              |
| --------------------------- | ---------------------------------------------------------------------------------------------------------------------------------- | --------------------------- |
| Handover Reconfiguration    | `rrc_ue_message_handlers.cpp` (`get_rrc_ue_handover_reconfiguration_context`, `handle_handover_reconfiguration_complete_expected`) | TS 38.331 section 5.3.5.5.2 |
| Handover Containers         | `rrc_ue_message_handlers.cpp`, `rrc_ue_impl.cpp`                                                                                   | TS 38.331 section 11.2.2    |
| Conditional Reconfiguration | `rrc_ue_message_handlers.cpp` (`get_rrc_ue_cond_reconfiguration_context`)                                                          | TS 38.331 section 5.3.5.13  |

#### Handover Reconfiguration

Prepares the `RRCReconfiguration` with reconfiguration with sync for an intra-CU handover (TS 38.331 section 5.3.5.5.2).
The RRC UE of the source creates the transaction and protects the PDU with PDCP on SRB1. The CU-CP sends the PDU to the
source DU in the F1AP UE Context Modification Request.

The RRC UE of the target waits for the `RRCReconfigurationComplete` with the same transaction ID. The target UE then
becomes connected and counts as a new RRC connection. The RRC UE also asks for the coarse UE location. On a timeout or a
cancellation, the RRC UE asks for the release of the target UE, unless the caller handles the release.

```mermaid
sequenceDiagram
    participant UE
    participant SRC as RRC UE (source)
    participant TGT as RRC UE (target)
    participant CUCPP as CU-CP

    CUCPP->>SRC: get_rrc_ue_handover_reconfiguration_context()
    SRC->>CUCPP: RRCReconfiguration PDU and transaction ID
    Note over CUCPP: Send the PDU through the source DU
    CUCPP->>TGT: handle_handover_reconfiguration_complete_expected()
    UE->>TGT: RRCReconfigurationComplete
    Note over TGT: UE state becomes connected
    TGT->>CUCPP: Success
```

#### Handover Containers

Packs and unpacks the inter-node RRC messages of an inter-CU handover (TS 38.331 section 11.2.2). The messages go over
NG or over Xn.

- `get_packed_handover_preparation_message` packs the `HandoverPreparationInformation` at the source. It carries the UE
  capabilities and an AS-Config with the current DRB configuration.
- `handle_rrc_handover_preparation_info` stores and parses the UE capabilities at the target.
- `get_rrc_handover_command` packs the `RRCReconfiguration` of the target into a `HandoverCommand`. The RRC UE stores
  T304 from the cell group configuration.
- `handle_rrc_handover_command` unpacks the `HandoverCommand` at the source. It protects the `RRCReconfiguration` with
  PDCP on SRB1, so that the source DU can send it to the UE.

The CU-CP also uses `get_transfer_context` for a UE that moves to a new RRC UE in the same CU-CP. The transfer context
carries the security context, the measurement configuration, the SRBs, the UP context, the UE capabilities and the
location measurement info.

#### Conditional Reconfiguration

Prepares a conditional handover at the source (TS 38.331 section 5.3.5.13). The RRC UE packs an `RRCReconfiguration`
with the measurement configuration for the candidates and the measurement gap configuration. The
`conditionalReconfiguration` lists each candidate with up to two measurement IDs as execution condition. Each candidate
also carries the `RRCReconfiguration` that the target prepared. The RRC UE protects the PDU with PDCP on SRB1. The CU-CP
sends it to the source DU and waits for the `RRCReconfigurationComplete` on the source UE.

A target candidate packs its `RRCReconfiguration` without a DL-DCCH wrapper and without PDCP protection. The RRC UE
stores T304 from the cell group configuration. To cancel the conditional handover, the CU-CP removes the candidates with
an [RRC Reconfiguration](#rrc-reconfiguration).

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE (source)
    participant CUCPP as CU-CP

    CUCPP->>RRC: get_rrc_ue_cond_reconfiguration_context()
    Note over RRC: Pack the candidates and their execution conditions
    RRC->>CUCPP: RRCReconfiguration PDU and transaction ID
    Note over CUCPP: Send the PDU through the source DU
    CUCPP->>RRC: handle_handover_reconfiguration_complete_expected()
    UE->>RRC: RRCReconfigurationComplete
    RRC->>CUCPP: Success
```

### NAS Transport

| Procedure               | File                                                              | 3GPP reference          |
| ----------------------- | ----------------------------------------------------------------- | ----------------------- |
| DL Information Transfer | `rrc_ue_message_handlers.cpp` (`handle_dl_nas_transport_message`) | TS 38.331 section 5.7.1 |
| UL Information Transfer | `rrc_ue_message_handlers.cpp` (`handle_ul_info_transfer`)         | TS 38.331 section 5.7.2 |

#### DL Information Transfer

Sends a NAS PDU from the AMF to the UE (TS 38.331 section 5.7.1). The RRC UE uses SRB2 when it exists, else SRB1. For a
UE in RRC Inactive, the RRC UE stores the NAS PDU and asks the CU-CP for RAN paging. It sends the stored PDUs after the
[RRC Resume](#rrc-resume).

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant CUCPP as CU-CP
    participant NGAP

    NGAP->>RRC: handle_dl_nas_transport_message()
    alt UE in RRC Inactive
        Note over RRC: Store the NAS PDU
        RRC->>CUCPP: on_ran_paging_required()
        Note over CUCPP: Start RAN paging
    else
        RRC->>UE: DLInformationTransfer (DL-DCCH)
    end
```

#### UL Information Transfer

Sends a NAS PDU from the UE to the AMF (TS 38.331 section 5.7.2). The RRC UE adds the user location info: NR-CGI, TAI,
TAC list and the UE-derived location of an NTN cell. When no NGAP is connected to the UE, the RRC UE asks for a UE
release.

```mermaid
sequenceDiagram
    participant UE
    participant RRC as RRC UE
    participant NGAP

    UE->>RRC: ULInformationTransfer (UL-DCCH)
    Note over RRC: Add the user location info
    RRC->>NGAP: on_ul_nas_transport_message()
    Note over NGAP: Send UL NAS Transport to the AMF
```
