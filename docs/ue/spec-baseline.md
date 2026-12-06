<!--
SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
SPDX-License-Identifier: BSD-3-Clause-Open-MPI
-->

# UE specification baseline

## Freeze rule

For each 3GPP specification, use the latest Release 18 version ETSI published through October 2026, subject to the
exceptions below. Exclude RAN5 pointer editions that defer the requirements to Release 19 and mark the corresponding
Release 18 clauses or annexes void. For the six conformance specifications in the re-survey, use the maintainer-approved
local Release 18 editions that retain normative content.

TS 38.331 is pinned to v18.8.0 to match the generated RRC ASN.1 in the
[OCUDU header](../../include/ocudu/asn1/rrc_nr/rrc_nr.h), as recorded in [ADR 0001](adr/0001-ocudu-baseline.md). The
3GPP version in the header is dated 2025-12 and the ETSI cover is dated 2026-02. Several core NR specifications were
published in 2026-09. TS 38.331 v18.8.0 governs air-interface RRC signalling when another pinned specification relies on
an IE or procedure that is absent or differs in v18.8.0. Treat a feature as not configured if v18.8.0 cannot signal it.
When an upstream merge updates `include/ocudu/asn1/rrc_nr/rrc_nr.h`, open an issue to update the pin.

Use the versions below for unqualified references in issues, code and tests. Cite the version explicitly when using a
different edition, and adopt changes to the baseline through an issue. A pin fixes the version for citations and leaves
non-roadmap topics such as IMS, slicing, multi-SIM and GBA outside project scope. See [UE specifications](specs.md) for
access and citation rules.

## Pinned versions

The private specification checkout at `../ocudu-ue-specs` holds the source documents and
`UE_Specs_Master_Index_v5.xlsx`. The workbook's `Version_Survey` and the publisher covers establish the pins, with the
first nine entries checked against ETSI again in the re-survey. The [public index](planning/spec_master_index/index.csv)
records what was originally collected. For ETSI documents the date is the ETSI cover month. For GSMA, USB-IF and SCF
documents the date and version are from their own editions. A dash in the label column indicates that the repository has
no corresponding `spec:*` label.

| Specification   | Title                                                                  | Pinned version | ETSI or publisher date | Layer                      | GitHub label      |
| --------------- | ---------------------------------------------------------------------- | -------------- | ---------------------- | -------------------------- | ----------------- |
| TS 38.508-1     | UE conformance, Part 1 — Common test environment                       | v18.7.0        | 2025-08                | Conformance, cross-layer   | `spec:38.508-1`   |
| TS 38.509       | Special conformance testing functions for UE                           | v18.1.0        | 2026-02                | Conformance, NAS / PDCP    | `spec:38.509`     |
| TS 38.523-1     | UE conformance, Part 1 — Protocol                                      | v18.3.0        | 2025-05                | Conformance, RRC / NAS     | `spec:38.523-1`   |
| TS 38.523-3     | UE conformance, Part 3 — Protocol test suites                          | v18.7.0        | 2026-07                | Conformance, TTCN-3        | —                 |
| TS 38.521-1     | UE radio conformance, Part 1 — Range 1 standalone                      | v18.7.0        | 2025-08                | Conformance, RF / PHY      | —                 |
| TS 38.521-4     | UE radio conformance, Part 4 — Performance                             | v18.8.0        | 2025-10                | Conformance, RF / PHY      | `spec:38.521-4`   |
| TS 38.533       | UE conformance — Radio resource management                             | v18.8.0        | 2025-10                | Conformance, RRM           | `spec:38.533`     |
| TS 27.007       | AT command set for UE                                                  | v18.8.0        | 2025-01                | Host interface             | `spec:27.007`     |
| TS 38.306       | UE radio access capabilities                                           | v18.11.0       | 2026-09                | RRC / radio capabilities   | `spec:38.306`     |
| TS 38.300       | NR and NG-RAN overall description (Stage 2)                            | v18.11.0       | 2026-09                | NR architecture            | `spec:38.300`     |
| TS 38.211       | Physical channels and modulation                                       | v18.10.0       | 2026-09                | PHY                        | `spec:38.211`     |
| TS 38.212       | Multiplexing and channel coding                                        | v18.8.0        | 2026-02                | PHY                        | `spec:38.212`     |
| TS 38.213       | Physical layer procedures for control                                  | v18.9.0        | 2026-09                | PHY / MAC                  | `spec:38.213`     |
| TS 38.214       | Physical layer procedures for data                                     | v18.11.0       | 2026-09                | PHY                        | `spec:38.214`     |
| TS 38.215       | Physical layer measurements                                            | v18.5.0        | 2026-07                | PHY / RRM                  | `spec:38.215`     |
| TS 38.321       | Medium Access Control (MAC) protocol                                   | v18.10.0       | 2026-08                | MAC                        | `spec:38.321`     |
| TS 38.322       | Radio Link Control (RLC) protocol                                      | v18.2.0        | 2025-01                | RLC                        | `spec:38.322`     |
| TS 38.323       | Packet Data Convergence Protocol (PDCP)                                | v18.5.0        | 2025-04                | PDCP                       | `spec:38.323`     |
| TS 37.324       | Service Data Adaptation Protocol (SDAP)                                | v18.0.0        | 2024-05                | SDAP                       | `spec:37.324`     |
| TS 38.331       | Radio Resource Control (RRC) protocol                                  | v18.8.0        | 2026-02                | RRC                        | `spec:38.331`     |
| TS 38.304       | UE procedures in idle mode and RRC inactive state                      | v18.6.0        | 2026-04                | RRC / cell selection       | `spec:38.304`     |
| TS 24.501       | Non-Access-Stratum (NAS) protocol for 5GS (Stage 3)                    | v18.14.0       | 2026-09                | NAS                        | `spec:24.501`     |
| TS 24.007       | Mobile radio interface signalling layer 3 — General aspects            | v18.3.0        | 2024-10                | NAS / message encoding     | —                 |
| TS 23.003       | Numbering, addressing and identification                               | v18.8.0        | 2026-08                | NAS / identifiers          | `spec:23.003`     |
| TS 23.122       | NAS functions related to mobile stations in idle mode                  | v18.11.0       | 2025-07                | NAS / PLMN selection       | —                 |
| TS 33.501       | Security architecture and procedures for 5GS                           | v18.12.0       | 2026-07                | Security                   | `spec:33.501`     |
| TS 33.102       | 3G security architecture                                               | v18.0.0        | 2024-04                | Security / USIM            | —                 |
| TS 33.220       | Generic Bootstrapping Architecture (GBA)                               | v18.3.0        | 2024-05                | Security / key derivation  | —                 |
| TS 35.206       | MILENAGE, Document 2 — Algorithm specification                         | v18.0.0        | 2024-05                | USIM / security            | `spec:35.206`     |
| TS 35.207       | MILENAGE, Document 3 — Implementors' test data                         | v18.0.0        | 2024-05                | USIM / security            | —                 |
| TS 35.208       | MILENAGE, Document 4 — Design conformance test data                    | v18.0.0        | 2024-05                | USIM / security            | —                 |
| TS 31.102       | Characteristics of the USIM application                                | v18.11.0       | 2026-10                | USIM                       | `spec:31.102`     |
| TS 38.413       | NG Application Protocol (NGAP)                                         | v18.11.0       | 2026-09                | NGAP / test AMF            | —                 |
| TS 29.281       | GPRS Tunnelling Protocol User Plane (GTPv1-U)                          | v18.4.0        | 2025-09                | GTP-U / test UPF           | —                 |
| TS 23.501       | System architecture for 5GS                                            | v18.12.0       | 2026-01                | 5GS architecture           | —                 |
| TS 23.502       | Procedures for 5GS                                                     | v18.14.0       | 2026-07                | 5GS procedures / mobility  | `spec:23.502`     |
| TS 38.401       | NG-RAN architecture description                                        | v18.7.0        | 2025-10                | NG-RAN / F1 mobility       | `spec:38.401`     |
| TS 38.423       | Xn Application Protocol (XnAP)                                         | v18.9.0        | 2026-07                | XnAP / mobility            | —                 |
| TS 38.415       | PDU session user plane protocol                                        | v18.2.0        | 2025-03                | PDU session user plane     | —                 |
| TS 38.101-1     | UE radio transmission and reception, Part 1 — Range 1 standalone       | v18.15.0       | 2026-10                | RF / PHY                   | `spec:38.101-1`   |
| TS 38.101-4     | UE radio transmission and reception, Part 4 — Performance requirements | v18.13.0       | 2026-10                | PHY / demodulation         | `spec:38.101-4`   |
| TS 38.133       | Requirements for support of radio resource management                  | v18.15.0       | 2026-10                | RRM                        | `spec:38.133`     |
| TR 38.901       | Study on channel models for frequencies from 0.5 to 100 GHz            | v18.1.0        | 2026-02                | PHY / channel models       | —                 |
| TS 31.101       | UICC-terminal interface — Physical and logical characteristics         | v18.1.0        | 2024-07                | UICC                       | —                 |
| ETSI TS 102 221 | UICC-terminal interface — Physical and logical characteristics         | v18.4.0        | 2026-05                | UICC                       | —                 |
| TS 36.509       | Special conformance testing functions for UE                           | v18.0.0        | 2026-10                | Conformance / test control | —                 |
| GSMA TS.11      | Device Field and Lab Test Guidelines                                   | v55.0          | 2026-07                | Conformance, cross-layer   | `spec:gsma-ts.11` |
| GSMA TS.34      | IoT Device Connection Efficiency Guidelines                            | v15.0          | 2026-10                | RRC / NAS / host interface | `spec:gsma-ts.34` |
| GSMA TS.32      | Technical Adaptation of Devices through Late Customisation             | v22.0          | 2026-05                | RRC / NAS / host interface | —                 |
| GSMA TS.37      | Requirements for Multi SIM Devices                                     | v12.0          | 2026-04                | RRM / NAS / host interface | —                 |
| GSMA NG.114     | IMS Profile for Voice, Video and Messaging over 5GS                    | v11.0          | 2026-09                | IMS / NAS                  | —                 |
| GSMA NG.116     | Generic Network Slice Template                                         | v10.0          | 2024-10                | 5GS / network slicing      | —                 |
| USB-IF MBIM     | Mobile Broadband Interface Model                                       | v1.0 Errata-1  | 2013-05                | Host interface             | `spec:mbim`       |
| SCF 222         | 5G FAPI — PHY API Specification                                        | v10.00         | 2025-07                | PHY / MAC interface        | `spec:scf-fapi`   |

## Re-survey and pointer editions

The first nine entries predate the workbook's `Version_Survey`. The table compares their local PDF covers with the
latest Release 18 PDFs ETSI published by the freeze date. It also records the two local pointer editions for
applicability and the common implementation conformance statement (ICS).

| Index ID | Specification | PDF in the private clone (ETSI cover date) | Latest ETSI Release 18 edition at freeze                                                                              | Baseline decision                                                              |
| -------- | ------------- | ------------------------------------------ | --------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------ |
| 3G-01    | TS 38.508-1   | v18.7.0 (2025-08)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13850801/18.08.00_60/ts_13850801v180800p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §4 redirects. §§5–7 and Annexes A–C are void.  |
| 3G-02    | TS 38.509     | v18.1.0 (2026-02)                          | [v18.1.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/138509/18.01.00_60/ts_138509v180100p.pdf) (2026-02)      | Pinned.                                                                        |
| 3G-03    | TS 38.523-1   | v18.3.0 (2025-05)                          | [v18.4.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852301/18.04.00_60/ts_13852301v180400p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §4 redirects. §§5–14 are void.                 |
| 3G-04    | TS 38.523-3   | v18.7.0 (2026-07)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852303/18.08.00_60/ts_13852303v180800p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §4 redirects. §§5–11 and Annexes A–D are void. |
| 3G-05    | TS 38.521-1   | v18.7.0 (2025-08)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852101/18.08.00_60/ts_13852101v180800p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §4 redirects. §§5–7 and Annexes A–J are void.  |
| 3G-06    | TS 38.521-4   | v18.8.0 (2025-10)                          | [v18.11.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852104/18.11.00_60/ts_13852104v181100p.pdf) (2026-10) | not adopted: pointer to Rel-19. §4 redirects. §§5–11 and Annexes A–H are void. |
| 3G-07    | TS 38.533     | v18.8.0 (2025-10)                          | [v18.9.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/138533/18.09.00_60/ts_138533v180900p.pdf) (2026-10)      | not adopted: pointer to Rel-19. §4 redirects. §§5–19 and Annexes A–I are void. |
| 3G-08    | TS 27.007     | v18.8.0 (2025-01)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/127000_127099/127007/18.08.00_60/ts_127007v180800p.pdf) (2025-01)      | Pinned.                                                                        |
| 3G-09    | TS 38.306     | v18.11.0 (2026-09)                         | [v18.11.0](https://www.etsi.org/deliver/etsi_ts/138300_138399/138306/18.11.00_60/ts_138306v181100p.pdf) (2026-09)     | Pinned.                                                                        |
| 3G-35    | TS 38.523-2   | v18.3.0 (2026-10)                          | [v18.3.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852302/18.03.00_60/ts_13852302v180300p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §4 redirects. Annex A is void.                 |
| 3G-36    | TS 38.508-2   | v18.8.0 (2026-10)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13850802/18.08.00_60/ts_13850802v180800p.pdf) (2026-10)  | not adopted: pointer to Rel-19. §3 redirects. Annexes A–C are void.            |

The agreed TS 38.521-4 v18.8.0 pin matches the local edition used for clause citations in
[#118](https://github.com/FregataOrg/ocudu-ue/issues/118). ETSI also published
[v18.10.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852104/18.10.00_60/ts_13852104v181000p.pdf) (2026-04),
which retains Release 18 test clauses.

## Specification dependencies

The project maintainer or the specification repository maintainer obtains missing documents for the private checkout.
The affected issues track acquisition as agreed in
[#16](https://github.com/FregataOrg/ocudu-ue/issues/16#issuecomment-7455138588).

- TS 36.509 v18.0.0 defines the test-control messages referenced by TS 38.509 §6.
  [#144](https://github.com/FregataOrg/ocudu-ue/issues/144),
  [ETSI PDF](https://www.etsi.org/deliver/etsi_ts/136500_136599/136509/18.00.00_60/ts_136509v180000p.pdf).
- TS 38.523-2 and TS 38.508-2 Release 19 provide the protocol test applicability and common ICS needed for
  [#146](https://github.com/FregataOrg/ocudu-ue/issues/146).
- Microsoft MBIM extensions (MBIMEx) are needed to make the host-interface design decision in
  [#148](https://github.com/FregataOrg/ocudu-ue/issues/148).
- GSMA TS.11 v55.0 Annex E contains the coverage-loss test procedures. Its worksheet in Annex G covers applicability. If
  the standalone Annex E is unavailable, [#151](https://github.com/FregataOrg/ocudu-ue/issues/151) allows a
  project-defined coverage-loss scenario.

TS 38.101-1 §5.4.3 covers the UE synchronisation raster. TS 38.104 is outside the baseline.
