# Cell Measurement Manager

The Cell Measurement Manager owns the measurement side of mobility (TS 38.331 section 5.5). One instance serves the
whole CU-CP. It holds the cell topology: the serving cell parameters, the neighbor relations and the report
configurations. From this topology it builds the `rrc_meas_cfg` that an `RRCReconfiguration` carries to a UE:
measurement objects, report configurations and measurement IDs. It also evaluates the measurement reports of the UE.
When a neighbor is better than the serving cell, it notifies the [Mobility Manager](../mobility_manager/README.md)
through `cell_meas_mobility_manager_notifier`. The per-UE measurement IDs and results are in the
`cell_meas_manager_ue_context` of each CU-CP UE, which the [UE Manager](../ue_manager/README.md) owns.

- It gets the serving cell parameters (PCI, band, SSB frequency, SMTC) from the DU Processor at F1 Setup and at gNB-DU
  Configuration Update.
- It accepts runtime changes of cells, neighbor relations, report configurations and serving-cell periodic reports
  through `cu_cp_mobility_config_handler` (`include/ocudu/cu_cp/cu_cp_command_handler.h`).
- It adds the NTN neighbor information of a serving cell (`update_ntn_neighbour_info()`) to the measurement objects.
- It keeps the cell measurements of the last report of a UE, which NRPPa uses for E-CID positioning.

The public contract is the `cell_meas_manager` class (`cell_meas_manager_impl.h`). It has no separate public header
under `include/ocudu/cu_cp/`.

---

## Message Flow

### Measurement Configuration

A CU-CP routine asks the RRC UE for a measurement configuration each time it builds an `RRCReconfiguration` (TS 38.331
section 5.5.2). The routines are the first PDU Session Resource Setup, PDU Session Resource Modify and Release, the
handover target routines, RRC Resume and Conditional Handover (CHO). The RRC UE forwards the request through
`cu_cp_impl::handle_measurement_config_request()`. A config always removes the previous config of the UE first. A
serving cell without neighbors and without a periodic report gives a removal-only config. With `cond_meas` set and a
list of candidate PCIs, the manager builds the CHO measurement config for these candidates.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant Routine as CU-CP Routine
        participant RRC as RRC UE
        participant CellMeas as Cell Meas Manager
    end

    Routine->>RRC: generate_meas_config(current_cfg, cond_meas, candidate_pcis)
    RRC->>CellMeas: get_measurement_config(ue_index, nci, current_cfg, cond_meas, candidate_pcis)
    Note over CellMeas: Allocate meas object IDs and meas IDs<br/>Build meas objects and report configs
    CellMeas-->>RRC: rrc_meas_cfg
    Note over RRC: Store the config and the serving cell meas object
    RRC-->>Routine: rrc_meas_cfg
    Routine->>RRC: Send RRCReconfiguration with the meas config
    RRC->>DU: DL RRC Message Transfer
    DU->>UE: RRCReconfiguration
    UE->>DU: RRCReconfigurationComplete
    DU->>RRC: UL RRC Message Transfer
```

### Measurement Report Evaluation

The UE sends a `MeasurementReport` when a configured report triggers (TS 38.331 section 5.5.5), for example event A3 (TS
38.331 section 5.5.4.4). The manager drops a report with an unknown measurement ID. It stores the cell measurements for
positioning. Then it evaluates the report by the report configuration of the measurement ID:

- A periodic report of the serving cell selects the strongest neighbor whose SSB-RSRP is higher than the serving cell by
  more than `periodic_ho_rsrp_offset`. The neighbor must be a configured neighbor of the serving cell. The offset -1
  disables handover from periodic reports.
- An event report selects the best neighbor cell of a serving measurement object. Without one, it selects the strongest
  neighbor.

```mermaid
sequenceDiagram
    participant UE
    participant DU
    box CU-CP
        participant RRC as RRC UE
        participant CellMeas as Cell Meas Manager
        participant MobMgr as Mobility Manager
    end

    UE->>DU: MeasurementReport
    DU->>RRC: UL RRC Message Transfer
    Note over RRC: Decode into rrc_meas_results
    RRC->>CellMeas: report_measurement(ue_index, meas_results)
    Note over CellMeas: Store measurements for positioning
    alt Periodic report
        Note over CellMeas: Strongest neighbor above serving cell plus offset
    else Event report
        Note over CellMeas: Best neighbor cell or strongest neighbor
    end
    opt Neighbor better than serving cell
        CellMeas->>MobMgr: on_neighbor_better_than_spcell()
        Note over MobMgr: Decide on handover
    end
```
