# Project story

The running record of the OCUDU UE project: where it stands, how it got there, and what comes next. The lead session
keeps it current with the `ue-lead` skill (`.claude/skills/ue-lead/SKILL.md`); it is updated by pull request after
merges and decisions. Plans live in the issues, rules in the ADRs and guides; this page links to them and does not
repeat them.

## Where we are

Updated 2026-12-04.

- Chapter: Preparation, 6 of 20 issues closed (#3, #4, #5, #6, #7, #20).
- `main` builds the UE skeleton (`ue_all`: `ocudu_ue_support`, `oue`, `ue_version_test`) with presets, labels and
  requirement tags in place. CI: `C/C++ CI` (full gcc build, about 6 minutes warm) and `UE quality check` (clang
  ASan+UBSan on the reused libraries and the UE tests).
- Ready to start (dependencies closed): #1, #12, #13, #14, #16, #19 (any order, parallel); #8 (critical path, next after
  #6 and #7); #11 (after #6); #18 (after #4 and #6).
- Waiting on the maintainer:
  - #1: organization name for `CONTRIBUTORS.md`.
  - #36 and #37 (`needs-design`, entry of Phase 1a): L1/L2 interface v1 and executor model. They can be prepared during
    Preparation and Phase 0.
- Known follow-ups:
  - #8: switch `ue_quality.yml` to the presets of `CMakePresets.json`.
  - The Ubuntu mirror of the hosted runners was slow once (41 minutes of `apt` in `ccpp.yml`, #164); consider an apt
    cache in #8 if it repeats.
  - #16: TS 36.509, the Rel-19 versions of TS 38.523-2 and TS 38.508-2, and GSMA TS.11 Annex E are not in the
    specification repository yet.

## Next

1. Finish Preparation along its critical chain #8 → #9, with #10, #11 and #18 next to it. In parallel: the license chain
   #1 → #2 → #17 and #1 → #15, and the independent #12, #13, #14, #16, #19.
2. Phase 0 starts when #9 and #11 are closed (it also needs #5); its chain is #21 → #22 → #24 → #25 → #26 → #30 → #35.
3. Get the maintainer's decisions on #36 and #37 before Phase 1a.

## Chapters

### Chapter 0: investigation and planning (2026-11-30 to 2026-12-02)

- The initial investigation (implementation plan, module audit, L1/L2 interface draft, test strategy, test asset
  catalog, specification index) was written in the maintainer's Google Drive. It is now in
  [planning/](planning/README.md), as historical input.
- The plan became 154 issues in 8 milestones, written for agents. The generator is archived in
  [planning/issue_generator/](planning/issue_generator/README.md); since 2026-12-04 the issues on GitHub are the only
  source of truth.
- About 330 specification citations were checked against the documents in two rounds; 38 issues were corrected.
- The specifications moved from Drive into the private repository `FregataOrg/ocudu-ue-specs` with a greppable text
  extraction ([specs.md](specs.md)).
- A third-party review (2026-12-02) led to the fixes in #158 and to changes in #35, #59, #61, #89, #90, #106 and #130
  (default DRB SDAP header, DN ping target, timing advance for Msg3, independent PDSCH vector, Phase 0 criteria).

### Chapter 1: Preparation (from 2026-12-02)

| PR   | Issue | Result                                                                                             |
| ---- | ----- | -------------------------------------------------------------------------------------------------- |
| #155 | –     | `ue_quality.yml`: reused-library tests in CI                                                       |
| #156 | #3    | [ADR 0001](adr/0001-ocudu-baseline.md): baseline `690d1c25`, upstream sync by merge PR             |
| #157 | #4    | [ADR 0002](adr/0002-repo-layout.md): layout, namespace `ocudu::oue`, target names                  |
| #158 | –     | Planning inputs, `specs.md`, UE rules in `AGENTS.md`, REUSE attribution of the planning files      |
| #159 | –     | CI: `-march=x86-64-v3` and the ISA in ccache keys (SIGILL with `-march=native` and a shared cache) |
| #160 | –     | `ccpp.yml`: ccache (by the maintainer)                                                             |
| #161 | #20   | Inherited CI settled: Docker workflow disabled, duplicates removed, [ci.md](ci.md)                 |
| #162 | #5    | `ENABLE_UE`, `ue_all`, `ocudu_ue_support`, `oue`, smoke test                                       |
| #163 | #6    | Labels, `ue_add_gtest`, requirement tags, [testing.md](testing.md)                                 |
| #164 | #7    | `CMakePresets.json` (`ue-asan`, `ue-tsan`, `ue-rtsan`, `ue-fuzz`, `ue-gcov`, `ue-release`)         |

Lessons recorded in the guides:

- Objects built with `-march=native` crash with SIGILL when a ccache is restored on another runner CPU (#159, ci.md).
- GitHub caches are scoped to the branch and the default branch; after a CI change, `main` and branches build cold once.
- The top-level wrapper of `gtest_discover_tests` cannot pass a label list (testing.md).
- RealtimeSanitizer needs clang 20; the top-level build drops it silently, the UE build stops (testing.md).
