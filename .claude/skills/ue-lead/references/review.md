# Pull request review checklist

The lead reviews every implementer PR before the maintainer does, and comments on the PR with findings. Verify claims
against the tree, the CI logs and the specification text; do not trust the PR description alone.

## Scope and form

- `Closes #<n>`; one issue per PR. Stacked PRs say so and name their base.
- Only files in scope changed. Changes outside UE paths are in their own commit and the PR has `type:upstream` with a
  statement whether the change is meant for upstream (ADR 0001). Nothing under `.gitlab*`.
- Deviations from the issue are listed with the reason ("trust the tree").
- Sections present: summary, deviations, verification, "Spec interpretation notes", "References consulted" (or `None.`).
- Commits: `component: description`, lowercase, at most 50 characters in the subject; merge commits only from `main`
  merges.

## Code

- Layout, namespace and target names per ADR 0002; gNB names (`rrc_ue`, `ue_manager`, `ue_context`, `du_ue`) not reused.
- New files carry the SPDX header (`OCUDU contributors`, `BSD-3-Clause-Open-MPI`); `reuse lint` passes.
- `clang-format` applied; comments follow `docs/agents/code_comments.md`; time configuration uses chrono types.
- No code, comments, identifiers or structure from srsRAN 4G, UERANSIM or Open5GS. If "References consulted" lists AGPL
  files, compare the PR against them for copied structure.

## Tests

- Tests use `ue_add_gtest` with `ue` plus exactly one area label; `tsan` or `ue_rtsan` where needed.
- Each test records `OCUDU_TEST_REQUIREMENTS("UE-<plan ID>")` of the issue it verifies.
- Real assertions; no sleeps or wall-clock waits; randomness from `test_rng`.
- Every acceptance criterion of the issue is met and shown (command output or CI log).

## Specifications

- Each cited clause exists in the pinned version: `grep` the heading in `../ocudu-ue-specs/text/`.
- Equations and figures were read in the PDF, not from `text/`.
- No specification prose, tables or ASN.1 copied (`docs/ue/specs.md`).

## CI

- `C/C++ CI` and `UE quality check` succeeded on the head commit:
  `gh api repos/FregataOrg/ocudu-ue/commits/<sha>/check-runs --jq '.check_runs[] | [.name,.conclusion] | @tsv'`.
- For a failure, read the job log (`gh api repos/FregataOrg/ocudu-ue/actions/jobs/<id>/logs`) and separate code faults
  from infrastructure (runner, mirror, cache) before asking the implementer to change anything.
