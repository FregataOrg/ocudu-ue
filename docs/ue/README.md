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

## Other documents

| Document                                       | Content                                                                  |
| ---------------------------------------------- | ------------------------------------------------------------------------ |
| [workflow.md](workflow.md)                     | Issue, branch, commit, pull request and DCO rules                        |
| [story.md](story.md)                           | Motivation, problems and answers, how the milestones relate              |
| [dev-environment.md](dev-environment.md)       | Native and container builds, plus the gNB and Open5GS smoke test         |
| [test-subscriber.md](test-subscriber.md)       | Canonical subscriber profile for UE tests                                |
| [testing.md](testing.md)                       | Test levels, labels, `ue_add_gtest`, requirement tags                    |
| [ci.md](ci.md)                                 | CI workflows and inherited automation                                    |
| [licensing.md](licensing.md)                   | Licensing, SPDX headers and REUSE annotations                            |
| [third-party.md](third-party.md)               | Reference and dependency licenses, plus UE binary distribution options   |
| [clean-room.md](clean-room.md)                 | Rules for consulting reference implementations and using test binaries   |
| [specs.md](specs.md)                           | Access to the specifications (private repository) and citation rules     |
| [spec-baseline.md](spec-baseline.md)           | Pinned specification versions and freeze rules                           |
| [planning/README.md](planning/README.md)       | Initial investigation: implementation plan, audits, test strategy, index |
| [audit/code-reaudit.md](audit/code-reaudit.md) | Code reuse, test peers, library sizes and planning path map              |
| [audit/runtime-test-assets.md][runtime]        | ZeroMQ, gNB test mode, dummy PHY, fuzzing, Open5GS and benchmarks        |

[runtime]: audit/runtime-test-assets.md
