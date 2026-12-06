<!--
SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
SPDX-License-Identifier: BSD-3-Clause-Open-MPI
-->

# UE specification baseline

## Freeze rule

For each 3GPP specification, use the latest Release 18 version ETSI published through October 2026. For TS 38.331, use
v18.8.0 to match the generated RRC ASN.1 in the [OCUDU header](../../include/ocudu/asn1/rrc_nr/rrc_nr.h), as recorded in
[ADR 0001](adr/0001-ocudu-baseline.md). The 3GPP version in the header is dated 2025-12 and the ETSI edition of the same
version is dated 2026-02. Several core NR specifications were published in 2026-09. If editions disagree about an IE or
procedure that affects RRC signalling encoded over the air, follow TS 38.331 v18.8.0.

Use the versions below for unqualified references in issues, code and tests. Cite the version explicitly when using a
different edition, and adopt changes to the baseline through an issue. See [UE specifications](specs.md) for access and
citation rules.

## Pinned versions

The private specification checkout at `../ocudu-ue-specs` holds the source documents and
`UE_Specs_Master_Index_v5.xlsx`. The workbook's `Version_Survey` and the publisher covers establish the pins, with the
first nine entries checked against ETSI again below. The [public index](planning/spec_master_index/index.csv) records
what was originally collected. For ETSI documents the date is the ETSI cover month. For GSMA, USB-IF and SCF documents
the date and version are from their own editions. A dash in the label column indicates that the repository has no
corresponding `spec:*` label.

| Specification   | Title                                                                  | Pinned version | ETSI or publisher date | Layer                       | GitHub label      |
| --------------- | ---------------------------------------------------------------------- | -------------- | ---------------------- | --------------------------- | ----------------- |
| TS 38.508-1     | UE conformance, Part 1 — Common test environment                       | v18.8.0        | 2026-10                | Conformance, cross-layer    | `spec:38.508-1`   |
| TS 38.509       | Special conformance testing functions for UE                           | v18.1.0        | 2026-02                | Conformance, NAS / PDCP     | `spec:38.509`     |
| TS 38.523-1     | UE conformance, Part 1 — Protocol                                      | v18.4.0        | 2026-10                | Conformance, RRC / NAS      | `spec:38.523-1`   |
| TS 38.523-3     | UE conformance, Part 3 — Protocol test suites                          | v18.8.0        | 2026-10                | Conformance, TTCN-3         | —                 |
| TS 38.521-1     | UE radio conformance, Part 1 — Range 1 standalone                      | v18.8.0        | 2026-10                | Conformance, RF / PHY       | —                 |
| TS 38.521-4     | UE radio conformance, Part 4 — Performance                             | v18.11.0       | 2026-10                | Conformance, RF / PHY       | `spec:38.521-4`   |
| TS 38.533       | UE conformance — Radio resource management                             | v18.9.0        | 2026-10                | Conformance, RRM            | `spec:38.533`     |
| TS 27.007       | AT command set for UE                                                  | v18.8.0        | 2025-01                | Host interface              | `spec:27.007`     |
| TS 38.306       | UE radio access capabilities                                           | v18.11.0       | 2026-09                | RRC / radio capabilities    | `spec:38.306`     |
| TS 38.300       | NR and NG-RAN overall description (Stage 2)                            | v18.11.0       | 2026-09                | NR architecture             | `spec:38.300`     |
| TS 38.211       | Physical channels and modulation                                       | v18.10.0       | 2026-09                | PHY                         | `spec:38.211`     |
| TS 38.212       | Multiplexing and channel coding                                        | v18.8.0        | 2026-02                | PHY                         | `spec:38.212`     |
| TS 38.213       | Physical layer procedures for control                                  | v18.9.0        | 2026-09                | PHY / MAC                   | `spec:38.213`     |
| TS 38.214       | Physical layer procedures for data                                     | v18.11.0       | 2026-09                | PHY                         | `spec:38.214`     |
| TS 38.215       | Physical layer measurements                                            | v18.5.0        | 2026-07                | PHY / RRM                   | `spec:38.215`     |
| TS 38.321       | Medium Access Control (MAC) protocol                                   | v18.10.0       | 2026-08                | MAC                         | `spec:38.321`     |
| TS 38.322       | Radio Link Control (RLC) protocol                                      | v18.2.0        | 2025-01                | RLC                         | `spec:38.322`     |
| TS 38.323       | Packet Data Convergence Protocol (PDCP)                                | v18.5.0        | 2025-04                | PDCP                        | `spec:38.323`     |
| TS 37.324       | Service Data Adaptation Protocol (SDAP)                                | v18.0.0        | 2024-05                | SDAP                        | `spec:37.324`     |
| TS 38.331       | Radio Resource Control (RRC) protocol                                  | v18.8.0        | 2026-02                | RRC                         | `spec:38.331`     |
| TS 38.304       | UE procedures in idle mode and RRC inactive state                      | v18.6.0        | 2026-04                | RRC / cell selection        | `spec:38.304`     |
| TS 24.501       | Non-Access-Stratum (NAS) protocol for 5GS (Stage 3)                    | v18.14.0       | 2026-09                | NAS                         | `spec:24.501`     |
| TS 24.007       | Mobile radio interface signalling layer 3 — General aspects            | v18.3.0        | 2024-10                | NAS / message encoding      | —                 |
| TS 23.003       | Numbering, addressing and identification                               | v18.8.0        | 2026-08                | NAS / identifiers           | `spec:23.003`     |
| TS 23.122       | NAS functions related to mobile stations in idle mode                  | v18.11.0       | 2025-07                | NAS / PLMN selection        | —                 |
| TS 33.501       | Security architecture and procedures for 5GS                           | v18.12.0       | 2026-07                | Security                    | `spec:33.501`     |
| TS 33.102       | 3G security architecture                                               | v18.0.0        | 2024-04                | Security / USIM             | —                 |
| TS 33.220       | Generic Bootstrapping Architecture (GBA)                               | v18.3.0        | 2024-05                | Security / key derivation   | —                 |
| TS 35.206       | MILENAGE, Document 2 — Algorithm specification                         | v18.0.0        | 2024-05                | USIM / security             | `spec:35.206`     |
| TS 35.207       | MILENAGE, Document 3 — Implementors' test data                         | v18.0.0        | 2024-05                | USIM / security             | —                 |
| TS 35.208       | MILENAGE, Document 4 — Design conformance test data                    | v18.0.0        | 2024-05                | USIM / security             | —                 |
| TS 31.102       | Characteristics of the USIM application                                | v18.11.0       | 2026-10                | USIM                        | `spec:31.102`     |
| TS 38.413       | NG Application Protocol (NGAP)                                         | v18.11.0       | 2026-09                | NGAP / test AMF             | —                 |
| TS 29.281       | GPRS Tunnelling Protocol User Plane (GTPv1-U)                          | v18.4.0        | 2025-09                | GTP-U / test UPF            | —                 |
| TS 38.523-2     | UE conformance, Part 2 — Applicability of protocol test cases          | v18.3.0        | 2026-10                | Conformance / applicability | —                 |
| TS 38.508-2     | UE conformance, Part 2 — Common ICS proforma                           | v18.8.0        | 2026-10                | Conformance / common ICS    | —                 |
| TS 23.501       | System architecture for 5GS                                            | v18.12.0       | 2026-01                | 5GS architecture            | —                 |
| TS 23.502       | Procedures for 5GS                                                     | v18.14.0       | 2026-07                | 5GS procedures / mobility   | `spec:23.502`     |
| TS 38.401       | NG-RAN architecture description                                        | v18.7.0        | 2025-10                | NG-RAN / F1 mobility        | `spec:38.401`     |
| TS 38.423       | Xn Application Protocol (XnAP)                                         | v18.9.0        | 2026-07                | XnAP / mobility             | —                 |
| TS 38.415       | PDU session user plane protocol                                        | v18.2.0        | 2025-03                | PDU session user plane      | —                 |
| TS 38.101-1     | UE radio transmission and reception, Part 1 — Range 1 standalone       | v18.15.0       | 2026-10                | RF / PHY                    | `spec:38.101-1`   |
| TS 38.101-4     | UE radio transmission and reception, Part 4 — Performance requirements | v18.13.0       | 2026-10                | PHY / demodulation          | `spec:38.101-4`   |
| TS 38.133       | Requirements for support of radio resource management                  | v18.15.0       | 2026-10                | RRM                         | `spec:38.133`     |
| TR 38.901       | Study on channel models for frequencies from 0.5 to 100 GHz            | v18.1.0        | 2026-02                | PHY / channel models        | —                 |
| TS 31.101       | UICC-terminal interface — Physical and logical characteristics         | v18.1.0        | 2024-07                | UICC                        | —                 |
| ETSI TS 102 221 | UICC-terminal interface — Physical and logical characteristics         | v18.4.0        | 2026-05                | UICC                        | —                 |
| TS 36.509       | Special conformance testing functions for UE                           | v18.0.0        | 2026-10                | Conformance / test control  | —                 |
| GSMA TS.11      | Device Field and Lab Test Guidelines                                   | v55.0          | 2026-07                | Conformance, cross-layer    | `spec:gsma-ts.11` |
| GSMA TS.34      | IoT Device Connection Efficiency Guidelines                            | v15.0          | 2026-10                | RRC / NAS / host interface  | `spec:gsma-ts.34` |
| GSMA TS.32      | Technical Adaptation of Devices through Late Customisation             | v22.0          | 2026-05                | RRC / NAS / host interface  | —                 |
| GSMA TS.37      | Requirements for Multi SIM Devices                                     | v12.0          | 2026-04                | RRM / NAS / host interface  | —                 |
| GSMA NG.114     | IMS Profile for Voice, Video and Messaging over 5GS                    | v11.0          | 2026-09                | IMS / NAS                   | —                 |
| GSMA NG.116     | Generic Network Slice Template                                         | v10.0          | 2024-10                | 5GS / network slicing       | —                 |
| USB-IF MBIM     | Mobile Broadband Interface Model                                       | v1.0 Errata-1  | 2012-12                | Host interface              | `spec:mbim`       |
| SCF 222         | 5G FAPI — PHY API Specification                                        | v10.00         | 2025-07                | PHY / MAC interface         | `spec:scf-fapi`   |

## Re-survey of the first nine entries

The first nine entries predate the workbook's `Version_Survey`. Their local PDF covers were checked against the editions
ETSI published by the freeze date.

| Index ID | Specification | PDF in the private clone (ETSI cover date) | Pinned ETSI version                                                                                         | Result                           |
| -------- | ------------- | ------------------------------------------ | ----------------------------------------------------------------------------------------------------------- | -------------------------------- |
| 3G-01    | TS 38.508-1   | v18.7.0 (2025-08)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13850801/18.08.00_60/ts_13850801v180800p.pdf)  | Refers to Release 19 in §4       |
| 3G-02    | TS 38.509     | v18.1.0 (2026-02)                          | [v18.1.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/138509/18.01.00_60/ts_138509v180100p.pdf)      | Matches the edition in the clone |
| 3G-03    | TS 38.523-1   | v18.3.0 (2025-05)                          | [v18.4.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852301/18.04.00_60/ts_13852301v180400p.pdf)  | Refers to Release 19 in §4       |
| 3G-04    | TS 38.523-3   | v18.7.0 (2026-07)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852303/18.08.00_60/ts_13852303v180800p.pdf)  | Refers to Release 19 in §4       |
| 3G-05    | TS 38.521-1   | v18.7.0 (2025-08)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852101/18.08.00_60/ts_13852101v180800p.pdf)  | Refers to Release 19 in §4       |
| 3G-06    | TS 38.521-4   | v18.8.0 (2025-10)                          | [v18.11.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/13852104/18.11.00_60/ts_13852104v181100p.pdf) | Refers to Release 19 in §4       |
| 3G-07    | TS 38.533     | v18.8.0 (2025-10)                          | [v18.9.0](https://www.etsi.org/deliver/etsi_ts/138500_138599/138533/18.09.00_60/ts_138533v180900p.pdf)      | Refers to Release 19 in §4       |
| 3G-08    | TS 27.007     | v18.8.0 (2025-01)                          | [v18.8.0](https://www.etsi.org/deliver/etsi_ts/127000_127099/127007/18.08.00_60/ts_127007v180800p.pdf)      | Matches the edition in the clone |
| 3G-09    | TS 38.306     | v18.11.0 (2026-09)                         | [v18.11.0](https://www.etsi.org/deliver/etsi_ts/138300_138399/138306/18.11.00_60/ts_138306v181100p.pdf)     | Matches the edition in the clone |

The six newer pins are dated 2026-10. In particular, TS 38.521-4 v18.11.0 §4 points to Release 19, and its test clauses
and Annexes A–H are void. TS 38.521-4 v18.8.0 in the clone contains the Release 18 test material, including the clauses
cited by [#118](https://github.com/FregataOrg/ocudu-ue/issues/118). When an issue cites test material absent from a
pinned edition, consult the earlier local PDF listed above and cite its version explicitly.

## Documents still missing from the private checkout

The proposed owners below should coordinate additions to the private repository with the maintainer.

- **Six October 2026 Release 18 pins.** The specification repository maintainer obtains TS 38.508-1 v18.8.0, TS 38.523-1
  v18.4.0, TS 38.523-3 v18.8.0, TS 38.521-1 v18.8.0, TS 38.521-4 v18.11.0 and TS 38.533 v18.9.0. Keep the earlier
  editions for Release 18 clause citations.
- **TS 36.509 v18.0.0.** The implementer of #144 obtains the test-control message definitions referenced by TS 38.509
  §6. [Issue #144](https://github.com/FregataOrg/ocudu-ue/issues/144),
  [ETSI PDF](https://www.etsi.org/deliver/etsi_ts/136500_136599/136509/18.00.00_60/ts_136509v180000p.pdf).
- **TS 38.523-2 and TS 38.508-2, Release 19.** The implementer of #146 obtains the applicability and common ICS
  documents. The local Release 18 pins refer to Release 19 in TS 38.523-2 §4 and TS 38.508-2 §3.
  [Issue #146](https://github.com/FregataOrg/ocudu-ue/issues/146).
- **GSMA TS.11 v55.0 Annex E.** The implementer of #151 obtains the standalone test procedures for coverage loss, with
  the maintainer's GSMA access if needed. The clone includes the Annex E worksheet in the Annex G workbook.
  [Issue #151](https://github.com/FregataOrg/ocudu-ue/issues/151).
- **Microsoft MBIM extensions (MBIMEx).** The implementer of #148 obtains the extension documentation if the design
  selects MBIM and identifies the required version. The clone includes USB-IF MBIM v1.0 Errata-1.
  [Issue #148](https://github.com/FregataOrg/ocudu-ue/issues/148).

If conformance work needs the Release 19 test material referenced by the six October pins, the corresponding implementer
should obtain the required companion editions and cite them with their versions. TS 38.101-1 §5.4.3 covers the UE
synchronisation raster in scope for this project. TS 38.104 is outside the baseline.

## Reading the sources

Search `../ocudu-ue-specs/text/` for clauses and identifiers. The files are generated locally from the original
documents. PDF extracts retain form feeds for page lookup and include material beyond the table of contents, including
in TS 38.133, TS 38.331, TS 24.501, TS 23.502, TS 38.523-1 and TS 38.533. The Google Drive truncation noted in issue #16
is obsolete since the move to the private repository.

Use the original PDF for equations, figures and complex tables. Extracted equations may lose symbols or subscripts, and
text cannot reliably convey figure content or complex table layout. For material distributed as DOCX or XLSX, check the
original document or workbook when the extracted text or CSV lacks the needed layout or context.
