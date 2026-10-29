# UE Location Manager

The UE Location Manager holds the location reporting configuration of one UE, as the AMF requests it over NGAP (TS
38.413 section 8.12.1). Each `cu_cp_ue_impl` has one instance. For each location update of the UE, the manager decides
whether to report and builds the `location_report` that NGAP sends to the AMF. The flow towards the AMF is in
[NGAP](../../ngap/README.md#location-reporting).

The public contract is the `ue_location_manager` class (`ue_location_manager.h`). The request and report types
(`location_report_request`, `area_of_interest`) are in `include/ocudu/ran/cu_cp_location_reporting_types.h`.
`cu_cp_user_location_info_nr` is in `include/ocudu/ran/cu_cp_types.h`.

---

## Reporting Rules

### Configuration

The AMF sends a request in a Location Reporting Control message, or in the Initial Context Setup Request. A Handover
Request or a retrieved UE context can also carry one. The manager stores the request per event type and does not replace
the whole configuration. Thus change-of-serving-cell reporting and area-of-interest reporting can be active at the same
time, and the AMF can stop each one separately. A stop of area-of-interest reporting removes only the reference IDs that
the request names. The manager stops area-of-interest reporting when no area is left.

The manager rejects a request when a Location Reporting Reference ID appears more than once in the message (TS 38.413
section 8.12.1.3). It also rejects a reference ID that the current configuration already uses. For a rejected Location
Reporting Control, the CU-CP sends a Location Reporting Failure Indication with the cause from the manager.

A direct report request is not stored. The CU-CP answers it at once with `get_direct_location_report()`. The CU-CP also
sends an immediate report when the AMF requests change-of-serving-cell reporting (TS 38.413 section 8.12.1.2).

### Report Trigger

`cu_cp_impl::handle_location_update()` builds the current location of the UE and asks the manager for a report. These
events start a location update:

- a change of serving cell: intra-CU handover, RRC Reestablishment or RRC Resume
- a new coarse UE location from the RRC UE in an NTN cell

The manager builds a report for each update while a reporting type is active. It suppresses the report when
change-of-serving-cell is the only active type and the location did not change since the last report. The location
includes the serving cell and, in an NTN cell, the TAC and the Mapped Cell ID that the UE position gives.

### UE Presence in an Area of Interest

For each configured area of interest, the manager sets the presence of the UE to "in" when one of these matches:

- the serving cell, or the Mapped Cell ID in an NTN cell (TS 38.300 section 16.14.5)
- a TAI of the area: the UE-derived TAC, else a broadcast TAC of the cell
- a gNB of the RAN node list

In an NTN cell without a known UE position, an area with a cell list gives the presence "unknown". In all other cases
the presence is "out".

### Mobility

On an intra-CU handover and on an RRC Reestablishment, the new UE takes the location configuration of the old UE
(`get_config()` and `set_config()`). On an Xn handover, the Handover Request carries the location reporting request, so
that the target node continues the reporting that the AMF requested.
