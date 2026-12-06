# UE planning inputs

Documents produced during the initial investigation of the OCUDU UE (2026-11-30 to 2026-12-02). They were kept in the
maintainer's Google Drive and are copied here so that coding agents can read them without Drive access.

These documents are historical inputs. The GitHub issues define scope and acceptance criteria, and the ADRs in
[../adr/](../adr/) define layout and rules. The issues, ADRs and [clean-room policy](../clean-room.md) take precedence
over the archive. Each Markdown document starts with a note about its historical status.

## Known differences

Current decisions are recorded in the issues, ADRs and clean-room policy.

| Topic                 | These documents say                                                                                 | Current decision                                                                                                                  |
| --------------------- | --------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------- |
| MVP                   | `mvp_work_breakdown.csv`: all 13 tasks, up to Phase 3, before the MVP release                       | MVP is ping over the virtual L1, the end of Phase 1b                                                                              |
| Core network in PR CI | `test_strategy_and_harness_design.md`: virtual L1 E2E with Open5GS required on every PR             | PR CI uses an in-process fake AMF (#86); Open5GS runs in the nightly workflow (#89)                                               |
| Default DRB SDAP      | `implementation_plan.md`: one DRB without SDAP header                                               | The default DRB carries the UL SDAP header (TS 37.324 §5.2.1, TS 38.331 `SDAP-Config`); see #59 and #61                           |
| Ping target           | `implementation_plan.md`: `ping -I ue0 <UPF/DN IP>`                                                 | The nightly ping goes to a host in a separate data network behind the UPF N6 interface (#89)                                      |
| OCUDU version         | Paths and line numbers of OCUDU commit `ea1f0feb`                                                   | Baseline `690d1c25` ([ADR 0001](../adr/0001-ocudu-baseline.md))                                                                   |
| Layout                | `include/ocudu_ue/`, namespace `ocudu_ue`                                                           | [ADR 0002](../adr/0002-repo-layout.md)                                                                                            |
| Restricted references | `module_audit/oss_reference_map.csv` predates the clean-room policy                                 | The [clean-room policy](../clean-room.md) prohibits copying, translating, or designing from memory of restricted implementations. |
| Harness skeleton      | `ue_test_harness_skeleton.md`: tests contain only `SUCCEED()`; some signatures differ from the tree | Every issue requires real assertions                                                                                              |
| Upstream tracking     | Tracking jobs in the repository                                                                     | Monitoring runs outside the repository (ADR 0001)                                                                                 |
| Clause numbers        | As written                                                                                          | Checked against the specifications on 2026-12-02; the issues carry the corrected numbers                                          |

Links to `drive.google.com` and `docs.google.com` point to the maintainer's private Drive and are not accessible to
others.

## Contents

| Path                                  | Source document                                   | Content                                                                     |
| ------------------------------------- | ------------------------------------------------- | --------------------------------------------------------------------------- |
| `implementation_plan.md`              | OCUDU_OSS_UE_Implementation_Plan                  | Feasibility, reuse strategy, architecture, MVP, phases 0 to 3               |
| `ue_l1_l2_interface_draft.md`         | ue_l1_l2_interface_draft.md                       | Draft of `ue_l1_gateway` / `ue_l1_notifier` and the Split 7.2x boundary     |
| `test_strategy_and_harness_design.md` | OCUDU_OSS_UE_Test_Strategy_and_Harness_Design     | Test pyramid, reuse of OCUDU test doubles, sanitizers, fuzzing              |
| `ue_test_harness_skeleton.md`         | ue_test_harness_skeleton.md                       | gtest fixture sketches for Phase 0 and Phase 1                              |
| `module_audit/*.csv`                  | OCUDU_UE_Module_Audit (one CSV per sheet)         | Library reuse verdicts, FAPI hook mapping, reference map, work breakdown    |
| `test_asset_catalog/*.csv`            | OCUDU_UE_Test_Asset_Catalog (one CSV per sheet)   | Reusable test doubles, integration blueprints, CI config, phase test matrix |
| `spec_master_index/*.csv`             | UE_Specs_Master_Index_v5.xlsx (one CSV per sheet) | Specification index with versions and reading hints, version survey         |
| `data/audit_raw_report.json`          | audit_raw_report.json                             | Raw code audit of OCUDU `ea1f0feb` (library dependencies, gNB assumptions)  |
| `data/test_audit_raw_report.json`     | test_audit_raw_report.json                        | Raw test-asset audit of OCUDU `ea1f0feb`                                    |

Most documents are in Japanese. The specification index is a snapshot taken when the documents were downloaded; the
version baseline itself is decided in issue #16. The specification documents are not in this repository; see
[specs.md](../specs.md).

### Reading the CSV files

- `module_audit/*.csv` and `spec_master_index/*.csv`: row 1 is the header.
- `test_asset_catalog/*.csv`: row 1 is the sheet title, row 2 is empty, row 3 is the header.
- Rows whose first cell starts with `【` (for example `【フェーズ別サマリ】`) are summary rows at the end of a sheet,
  not data rows. `manual_action_required.csv` has no data rows.

### Reading the JSON files

A string value starting with `REMOVED`, and the key `_removed`, mark content taken out when importing (see below); the
value says what was removed and where the original is.

## Changes made when importing

- Google Docs exports are copied verbatim, with a note and a `markdownlint-disable-file` comment added at the top.
- Spreadsheet exports are split into one CSV file per sheet; `=HYPERLINK()` formulas are written as `label <url>`, and
  links to individual Drive files are removed from the specification index.
- In both audit JSON files the AGPL-3.0 license text previews of UERANSIM and srsRAN 4G are replaced by a note, and the
  source excerpts of UERANSIM (`section_2_7_ueransim.excerpts`, 9 files) are removed, following the clean-room rule that
  no AGPL code enters this repository. File lists of the reference projects remain.
- The excerpt of `cmake/modules/FindBackward.cmake` (Google Inc., MIT) is removed from `test_audit_raw_report.json`, so
  that all remaining excerpts are OCUDU code under BSD-3-Clause-Open-MPI.

## Licensing

The documents were written for this project and are licensed under BSD-3-Clause-Open-MPI (`REUSE.toml` in this
directory). The audit JSON files also quote OCUDU source files, which carry their own copyright lines.
