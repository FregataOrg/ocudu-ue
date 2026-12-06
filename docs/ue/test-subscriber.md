# UE test subscriber

Use this lab-only profile for UE tests that need a provisioned subscriber, including the Open5GS baseline.

| Field                                 | Value                              |
| ------------------------------------- | ---------------------------------- |
| IMSI                                  | `001010123456780`                  |
| MCC / MNC                             | `001` / `01`                       |
| SUCI protection scheme                | `0` (null scheme)                  |
| SUCI routing indicator                | `0` (one decimal digit)            |
| Home-network public key ID            | `0`                                |
| Subscriber key (K)                    | `00112233445566778899aabbccddeeff` |
| Operator key type                     | `opc`                              |
| OPc                                   | `63bfa50ee6523365ff14c1f45f88737d` |
| Authentication management field (AMF) | `8000`                             |
| Initial UE sequence number (SQN)      | `000000000000` (hexadecimal)       |
| APN / DNN                             | `internet`                         |
| S-NSSAI                               | SST `1`, no SD                     |
| Requested PDU session type            | `IPv4`                             |
| QoS index                             | `9`                                |
| Fixed IPv4 address                    | `10.45.1.2`                        |

Treat the IMSI and PLMN identifiers as strings to preserve leading zeroes. K, OPc and the authentication management
field are hexadecimal. The routing indicator uses the single-digit default for an unconfigured UE from TS 23.003 §2.2B.
The null scheme uses protection scheme ID `0` (TS 33.501 Annex C.1) and home-network public key ID `0` (TS 23.003
§2.2B).

The Open5GS container reads the seven fields `IMSI,K,OP_type,OPc,AMF,QCI,IP_alloc` from `SUBSCRIBER_DB` in
[open5gs.env](../../docker/open5gs/open5gs.env). The [subscriber import helper](../../docker/open5gs/add_users.py)
assigns the `internet` DNN and SST `1` without an SD. It sets no initial SQN in Open5GS. Start a fresh test UE with SQN
`000000000000` and rely on 5G AKA resynchronisation when needed (TS 33.501 §6.1.3.3).

Run Open5GS with `UE_IP_BASE=10.45.1` (subnet `10.45.1.0/24`) to match the fixed UE address. The upstream
`docker/open5gs/open5gs.env` defaults to `10.45.0`. Override it at runtime with `--env UE_IP_BASE=10.45.1` and leave the
upstream file intact. See the [development guide] for the full provisioning command.

Do not use the `ue01`–`ue03` rows in [subscriber_db.csv.example] as the canonical UE test profile. Those examples use
IMSIs ending in `789`, `790` and `791` and authentication management field `9001`.

[development guide]: dev-environment.md#start-open5gs-and-provision-the-subscriber
[subscriber_db.csv.example]: ../../docker/open5gs/subscriber_db.csv.example
