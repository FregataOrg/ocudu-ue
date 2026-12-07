# Premises and standing decisions

What the project rests on. Each item names where it is recorded; change an item only through that record (ADR, issue or
a decision of the maintainer).

## Goal

A 5G NR standalone UE in the OCUDU tree and under OCUDU's license. The motivation, the problems behind the plan and the
answers chosen are in `docs/ue/story.md`; this page lists the decisions that follow from them.

## People and tools

- The maintainer owns decisions, reviews every pull request with a second reviewer, and merges. The maintainer writes in
  Japanese; repository content (code, docs, issues, PRs, commits) is in English.
- The lead session (this skill) plans, assigns, reviews and keeps the story. It does not merge.
- Implementers: Codex and Claude Code sessions, run in parallel, each taking one issue to one pull request.
- Outside the repository: ChatGPT automation monitors upstream OCUDU daily, assesses the impact on open issues and can
  start workflows through `workflow_dispatch` (scheduled runs such as nightly Open5GS tests). Nothing in the repository
  depends on it (ADR 0001). Gemini was used to download specifications.
- Planning material and specifications are no longer read from Google Drive: the planning inputs are in
  `docs/ue/planning/`, the specifications in the private `FregataOrg/ocudu-ue-specs` (`docs/ue/specs.md`).

## Fixed decisions

| Decision                                                                                                                                                                                          | Record                                                                                                    |
| ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | --------------------------------------------------------------------------------------------------------- |
| License BSD-3-Clause-Open-MPI, SPDX headers, `reuse lint` clean                                                                                                                                   | [Licensing](../../../../docs/ue/licensing.md), [third-party licenses](../../../../docs/ue/third-party.md) |
| Consult any restricted project (including srsRAN Project and OAI) only to interpret a spec clause. Never copy or translate its implementation.                                                    | [Clean-room policy](../../../../docs/ue/clean-room.md)                                                    |
| Baseline: FregataOrg `main` at upstream `dev` `690d1c25` (not the 26.10 tag); upstream merged by `upstream/merge-<sha>` PRs                                                                       | ADR 0001                                                                                                  |
| Changes outside UE paths: own commit, PR label `type:upstream`, say whether meant for upstream; `.gitlab*` untouched                                                                              | ADR 0001                                                                                                  |
| Layout `include/ocudu/ue/<area>`, `lib/ue/<area>`, `apps/ue` (`oue`), namespace `ocudu::oue`; NAS codec `lib/nas`, `ocudu::nas`                                                                   | ADR 0002                                                                                                  |
| MVP = registration, PDU session and ping over the virtual L1 (end of Phase 1b)                                                                                                                    | `docs/ue/README.md`, #90                                                                                  |
| PR CI uses an in-process fake AMF; Open5GS runs nightly, started from outside                                                                                                                     | #86, #89, `docs/ue/ci.md`                                                                                 |
| GitHub Actions runs the full build on pushes (`ccpp.yml`), UE PR checks (`ue_pr.yml`), sanitizers (`ue_quality.yml`), and nightly TSan and coverage (`ue_nightly.yml`). Docker workflow disabled. | [CI](../../../../docs/ue/ci.md)                                                                           |
| Preparation and implementation are separate milestones                                                                                                                                            | milestones                                                                                                |
| Handover in Phase 1c in the order F1 (inter-DU) → N2 → Xn                                                                                                                                         | Phase 1c issues                                                                                           |
| gNB/UE split symmetry (Split 6, 7.2x, 8) is a Phase 2 design topic                                                                                                                                | #103                                                                                                      |
| Deferred until the maintainer opens issues: GPU/FPGA offload, 2-step RA, BWP switching, CA, NTN, multi-QoS SDAP and reflective QoS, OFH/eCPRI interop                                             | `docs/ue/README.md`                                                                                       |
| Specification baseline Rel-18; TS 38.331 v18.8.0 to match the ASN.1 code                                                                                                                          | #16, [specification baseline](../../../../docs/ue/spec-baseline.md)                                       |
| Issues in English, one issue per PR, merge commits, commit format and DCO rules. The GitHub issue defines the scope.                                                                              | [UE workflow](../../../../docs/ue/workflow.md), `ue-issue` skill                                          |
| Test labels, `ue_add_gtest`, requirement tags `UE-<plan ID>`, presets                                                                                                                             | `docs/ue/testing.md`                                                                                      |

## Constraints of the lead environment

- Pushing to `main` is blocked by the ruleset; merges need one approving review and use merge commits only.
- In some agent sandboxes the GitHub Actions REST API is partly blocked: check runs (`commits/<sha>/check-runs`) and job
  logs (`actions/jobs/<id>/logs`) work; cache and run listings may not.
- GitLab, 3GPP and ETSI may be unreachable from the shell; use the GitHub mirror `ocudu/ocudu` and the specification
  repository.
