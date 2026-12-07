# OCUDU UE

Documentation of the 5G NR SA user equipment developed in this repository on top of the OCUDU RAN code base. The UE
reuses OCUDU libraries wherever they fit and adds the UE-specific layers (UE MAC, RRC, NAS, USIM, UE PHY).

Work is planned as GitHub issues grouped in milestones. An issue carries the implementation plan; an agent or a
developer implements it in one pull request, which is reviewed and merged with a merge commit.

## Architecture decision records

| ADR                                | Title                                                |
| ---------------------------------- | ---------------------------------------------------- |
| [0001](adr/0001-ocudu-baseline.md) | OCUDU baseline and upstream synchronisation          |
| [0002](adr/0002-repo-layout.md)    | Repository layout, namespaces and naming for UE code |

## Roadmap

| Milestone                            | Goal                                                                                  |
| ------------------------------------ | ------------------------------------------------------------------------------------- |
| Preparation                          | Repository rules, build skeleton, CI, re-audits, specification baseline               |
| Phase 0 - Reverse Loopback           | OCUDU PDCP, RLC, security and RRC ASN.1 proven in UE direction against the gNB side   |
| Phase 1a - Virtual L1 + MAC/RRC      | L1/L2 interface, virtual L1 at the FAPI boundary, UE MAC and RRC up to SRB2/DRB setup |
| Phase 1b - NAS/AKA/TUN (MVP: ping)   | 5GMM/5GSM, 5G AKA, soft USIM, TUN; registration, PDU session and ping end to end      |
| Phase 1c - Mobility on Virtual L1    | Handover at L2/L3 in the order F1 (inter-DU), N2, Xn                                  |
| Phase 2a - Upper PHY (Split 7.2x)    | UE Upper PHY against the gNB Upper PHY in the frequency domain                        |
| Phase 2b - Lower PHY (Split 8 / ZMQ) | Initial synchronisation, OFDM, PRACH waveform, ZeroMQ end to end, real-time deadline  |
| Phase 3 - Real RF & Conformance      | USRP, timing advance, power control, RRM, test loops, host interfaces, robustness     |

Topics deferred until the maintainer opens issues for them: GPU/FPGA offload, 2-step random access, BWP switching,
carrier aggregation, NTN, SDAP with multiple QoS flows and reflective QoS, OFH/eCPRI interoperability.

## Build prerequisite

The shared security library requires MbedTLS development headers and libraries through `find_package(MbedTLS REQUIRED)`.
Phase 0 verified MbedTLS 2.28.8 (system package on Ubuntu 24.04) in CI and in `ocudu-ue-dev:local`; Ubuntu 22.04
(MbedTLS 2.28.0) and optional IPsec-MB auto-detection (`find_package(IPSecMB)`) were not tested in Phase 0.
See the [security build definition](../../lib/security/CMakeLists.txt#L9), the
[MbedTLS license note](third-party.md), and the
[native dependency instructions](dev-environment.md#install-native-build-dependencies).

## Other documents

| Document                                            | Content                                                     |
| --------------------------------------------------- | ----------------------------------------------------------- |
| [workflow.md](workflow.md)                          | Issue, branch, commit, pull request and DCO rules           |
| [story.md](story.md)                                | Motivation, problems, answers and milestone relationships   |
| [dev-environment.md](dev-environment.md)            | Native and container builds and the gNB–Open5GS smoke test  |
| [test-subscriber.md](test-subscriber.md)            | Canonical subscriber profile for UE tests                   |
| [testing.md](testing.md)                            | Test levels, labels, `ue_add_gtest`, requirement tags       |
| [ci.md](ci.md)                                      | CI workflows and inherited automation                       |
| [licensing.md](licensing.md)                        | Licensing, SPDX headers and REUSE annotations               |
| [third-party.md](third-party.md)                    | Reference and dependency licenses, UE binary distribution   |
| [clean-room.md](clean-room.md)                      | Rules for reference implementations and test binaries       |
| [specs.md](specs.md)                                | Private specification repository access and citation rules  |
| [spec-baseline.md](spec-baseline.md)                | Pinned specification versions and freeze rules              |
| [L1/L2 interface v1](design/l1-l2-interface.md)     | Shared contract for virtual L1 and UE PHY                    |
| [Phase 0 exit review](reports/phase0.md)            | Reverse loopback results, security scope, Phase 1 notes     |
| [planning/README.md](planning/README.md)            | Initial plan, audits, test strategy and index               |
| [Code re-audit](audit/code-reaudit.md)              | Code reuse, test peers, library sizes and planning path map |
| [Runtime test assets](audit/runtime-test-assets.md) | ZeroMQ, gNB modes, dummy PHY, fuzzing, Open5GS, benchmarks  |
| [PHY test assets](audit/phy-test-assets.md)         | PHY vectors, generators and test peers                      |
| [L2 link closure](audit/l2-base-link-closure.md)    | Libraries linked by UE L2 targets                           |
| [Development guide](../agents/ue_development.md)    | Agent workflow for implementation and verification          |
| [Development image](../../docker/ue/README.md)      | Build and run the UE development container                  |
