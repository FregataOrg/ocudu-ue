# Metrics Handler

The Metrics Handler builds the `cu_cp_metrics_report` of the CU-CP and delivers it in periodic report sessions.
`create_periodic_report_session()` opens a session with a period and a `cu_cp_metrics_report_notifier`. The returned
`metrics_report_session` changes the period with `reconfigure_request()` and closes the session with `stop()` or when it
is destroyed. At each expiry of the session timer, the handler collects the report on the CU-CP executor and delivers it
to the notifier of the session. The CU-CP opens one session at start when `metrics_report_period` is not zero.

The report has four parts:

- UE Manager: for each UE, the C-RNTI, the gNB-DU ID, the PCI of the PCell and the RRC state.
- DU repository: for each DU, the gNB-DU ID, the cells and the RRC connection counters of TS 28.552 (connection number,
  establishment, reestablishment and resume).
- NGAP repository: for each AMF, the AMF name, the connection state, the supported PLMNs and the NGAP counters of TS
  28.552 (PDU session setup per S-NSSAI, paging, UE-associated NG connection).
- Mobility Manager: the handover and Conditional Handover counters of TS 28.552 and the intra-gNB handover execution
  time.

The public contract is expressed through `include/ocudu/cu_cp/cu_cp_metrics_handler.h`. The report type is in
`include/ocudu/cu_cp/cu_cp_metrics_notifier.h`. `request_metrics_report()` builds one report and blocks until it is
ready. It is for unit tests.

---

## Reporting Flow

```mermaid
sequenceDiagram
    box CU-CP
        participant UEM as UE Manager
        participant DUR as DU Repository
        participant NGAPR as NGAP Repository
        participant MobMgr as Mobility Manager
        participant Metrics as Metrics Handler
    end
    participant Consumer

    Note over Metrics: Session timer expires
    Metrics->>UEM: handle_ue_metrics_report_request()
    Note over UEM: Return the per-UE info
    Metrics->>DUR: handle_du_metrics_report_request()
    Note over DUR: Return the per-DU cells and RRC counters
    Metrics->>NGAPR: handle_ngap_metrics_report_request()
    Note over NGAPR: Return the per-AMF state and NGAP counters
    Metrics->>MobMgr: handle_mobility_metrics_report_request()
    Note over MobMgr: Return the handover counters
    Metrics->>Consumer: notify_metrics_report_request(report)
    Note over Metrics: Restart the session timer
```
