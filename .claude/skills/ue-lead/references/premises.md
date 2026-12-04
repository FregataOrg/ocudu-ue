# Premises and standing decisions

What the project rests on. Each item names where it is recorded; change an item only through that record (ADR, issue or
the maintainer's decision written into `docs/ue/story.md`).

## Goal

An open-source 5G NR standalone UE built on the OCUDU RAN code base, reusing OCUDU's PDCP, RLC, security, ASN.1 and PHY
primitives and adding the UE-specific layers (MAC, RRC, NAS, USIM, gateway, UE PHY). Motivation: existing open UEs are
either AGPL (srsRAN 4G, UERANSIM) or not good enough to build on.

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

| Decision                                                                                                                                              | Record                        |
| ----------------------------------------------------------------------------------------------------------------------------------------------------- | ----------------------------- |
| License BSD-3-Clause-Open-MPI, SPDX headers, `reuse lint` clean                                                                                       | `AGENTS.md`, #1               |
| Clean room: srsRAN 4G, UERANSIM, Open5GS (AGPL) are read only to interpret specifications; never copied or translated                                 | `AGENTS.md`, #2               |
| Baseline: FregataOrg `main` at upstream `dev` `690d1c25` (not the 26.10 tag); upstream merged by `upstream/merge-<sha>` PRs                           | ADR 0001                      |
| Changes outside UE paths: own commit, PR label `type:upstream`, say whether meant for upstream; `.gitlab*` untouched                                  | ADR 0001                      |
| Layout `include/ocudu/ue/<area>`, `lib/ue/<area>`, `apps/ue` (`oue`), namespace `ocudu::oue`; NAS codec `lib/nas`, `ocudu::nas`                       | ADR 0002                      |
| MVP = registration, PDU session and ping over the virtual L1 (end of Phase 1b)                                                                        | `docs/ue/README.md`, #90      |
| PR CI uses an in-process fake AMF; Open5GS runs nightly, started from outside                                                                         | #86, #89, `docs/ue/ci.md`     |
| CI on GitHub Actions; `ccpp.yml` full build on every push; `ue_quality.yml` sanitizers; Docker workflow disabled                                      | `docs/ue/ci.md`               |
| Preparation and implementation are separate milestones                                                                                                | milestones                    |
| Handover in Phase 1c in the order F1 (inter-DU) → N2 → Xn                                                                                             | Phase 1c issues               |
| gNB/UE split symmetry (Split 6, 7.2x, 8) is a Phase 2 design topic                                                                                    | #103                          |
| Deferred until the maintainer opens issues: GPU/FPGA offload, 2-step RA, BWP switching, CA, NTN, multi-QoS SDAP and reflective QoS, OFH/eCPRI interop | `docs/ue/README.md`           |
| Specification baseline Rel-18; TS 38.331 v18.8.0 to match the ASN.1 code                                                                              | #16, `docs/ue/specs.md`       |
| Issues in English, one issue per PR, merge commits, the issue on GitHub is the source of truth                                                        | `AGENTS.md`, `ue-issue` skill |
| Test labels, `ue_add_gtest`, requirement tags `UE-<plan ID>`, presets                                                                                 | `docs/ue/testing.md`          |

## Constraints of the lead environment

- Pushing to `main` is blocked by the ruleset; merges need one approving review and use merge commits only.
- In some agent sandboxes the GitHub Actions REST API is partly blocked: check runs (`commits/<sha>/check-runs`) and job
  logs (`actions/jobs/<id>/logs`) work; cache and run listings may not.
- GitLab, 3GPP and ETSI may be unreachable from the shell; use the GitHub mirror `ocudu/ocudu` and the specification
  repository.
