# UE planning inputs

Documents produced during the initial investigation of the OCUDU UE (2026-11-30 to 2026-12-02). They were kept in the
maintainer's Google Drive and are copied here so that coding agents can read them without Drive access.

These documents are inputs, not specifications of the work. Where they disagree with an issue or an ADR, the issue or
the ADR wins. Known problems found during review (corrected in the issues, not in these copies):

- Several paths refer to OCUDU commit `ea1f0feb`; this repository is based on `690d1c25` (ADR 0001).
- The harness skeleton tests contain only `SUCCEED()`, and some signatures differ from the tree.
- The planned layout `include/ocudu_ue/` and namespace `ocudu_ue` are replaced by ADR 0002.
- Upstream tracking in the repository was dropped; monitoring runs outside the repository.
- Clause numbers were checked against the specifications on 2026-12-02; the issues carry the corrected numbers.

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

Most documents are in Japanese. The specification documents themselves are not in this repository; see the specification
baseline (issue #16) and [specs.md](../specs.md).

## Changes made when importing

- Google Docs exports are copied verbatim.
- Spreadsheet exports are split into one CSV file per sheet; `=HYPERLINK()` formulas are written as `label <url>`, and
  links to individual Drive files are removed from the specification index.
- In both audit JSON files the AGPL-3.0 license text previews of UERANSIM and srsRAN 4G are replaced by a note, and the
  source excerpts of UERANSIM (`section_2_7_ueransim.excerpts`, 9 files) are removed, following the clean-room rule that
  no AGPL code enters this repository. File lists of the reference projects remain.
