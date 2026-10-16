# CU-CP

![image](cu_cp.png)

The CU-CP, or Central Unit - Control Plane, is responsible for the handling of control plane messaging, specifically,
the control plane part of the PDCP protocol. In the CU-CP, there are five main components and four main interfaces. The
CU-CP communicates directly with the 5G Core (via the N2 interface), the CU-UP (via the E1 interface), the DU-high (via
the F1-c interface) and can also be connected to the near-RT RIC (via the E2 interface). This implementation takes a
UE-centric approach.

[Return to top level architecture diagram](../README.md).

## Components

- CU-UP Processor: Custom component for handling each CU-UP connected to the CU-CP. Multiple CU-UPs can be connected to
  one CU-CP, as a result the E1AP is created inside the CU-UP processor for each connected CU-UP.
- DU Processor: Custom component for handling DUs for connected to the CU-CP. Each connected DU has its own DU processor
  with bundled F1AP, PDCP, and RRC procedures. Each UE connected to the DU also has its own RRC UE containing the PDCP
  processes.
- UE Manager: Custom component for managing connected UEs in the CU-CP. Responsible for adding and removing UEs and
  providing relevant UE information to other processes. Communicates information to/from the CU-UP, DU and Core.
- Measurement Manager: Custom component for managing cell measurement within the gNB.
- Mobility Manager: Custom component for managing UE mobility in the CU-CP.

### E-CID RRC measurement freshness

When the Measurement Manager successfully converts and stores an RRC `MeasurementReport` for positioning, it records
the reception time using the CU-CP timer clock. NRPPa uses the same clock when deciding whether the stored measurement
can supply RRC-sourced quantities in an E-CID result. A stored measurement remains valid for up to 5 seconds after its
reception.

An on-demand E-CID request does not use RRC-sourced measured results after this interval. If no other requested
measurement is available, the E-CID Measurement Initiation procedure returns a failure with the
`requested_item_temporarily_not_available` cause. If the DU supplies valid NR Angle of Arrival information, the
procedure can instead return a successful E-CID response containing the DU-sourced result without the stale
RRC-sourced results.

Periodic E-CID reporting reuses the stored RRC measurement while it remains valid. After the measurement expires,
the periodic timer continues to run, but reports based on that measurement are not sent. A subsequent RRC
`MeasurementReport` replaces the stored result and reception time, so periodic reporting can resume on a later timer
expiry.

## Interfaces

- E2: Interface with the near-RT RIC.
- E1: Interface with the CU-UP.
- F1-c: Control plane interface with the DU.
- N2: Control plane interface with the 5G Core (AMF).
