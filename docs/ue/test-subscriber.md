# UE test subscriber

Use this lab-only profile for UE tests that need a provisioned subscriber, including the Open5GS baseline.

| Field | Value |
| --- | --- |
| IMSI | `001010123456780` |
| MCC / MNC | `001` / `01` |
| Subscriber key (K) | `00112233445566778899aabbccddeeff` |
| Operator key type | `opc` |
| OPc | `63bfa50ee6523365ff14c1f45f88737d` |
| Authentication management field (AMF) | `8000` |
| APN / DNN | `internet` |
| Slice SST | `1` |
| QoS index | `9` |
| Fixed IPv4 address | `10.45.1.2` |

Treat the IMSI and PLMN identifiers as strings to preserve leading zeroes. K, OPc and the authentication management
field are hexadecimal.

The Open5GS container reads the seven fields `IMSI,K,OP_type,OPc,AMF,QCI,IP_alloc` from `SUBSCRIBER_DB` in
[open5gs.env](../../docker/open5gs/open5gs.env). The [subscriber import helper](../../docker/open5gs/add_users.py)
assigns the `internet` DNN and SST `1` to this profile. The [development guide] describes the matching UPF subnet
and provisioning commands.

[development guide]: dev-environment.md#start-open5gs-and-provision-the-subscriber
