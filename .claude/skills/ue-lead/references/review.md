# Pull request review checklist

The lead reviews every implementer PR before the maintainer does, and comments on the PR with findings. Verify claims
against the tree, the CI logs and the specification text; do not trust the PR description alone.

## Scope and form

- One issue per PR. Use `Closes #<n>` when all acceptance criteria are met, or `Ref #<n>` for a maintainer-approved
  partial delivery. Stacked PRs say so and name their base.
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
- Apply the [clean-room checklist](../../../../docs/ue/clean-room.md#reviewer-checklist) to any restricted project.
  This includes GPL, AGPL, LGPL, OAI Public License and unlicensed projects, such as srsRAN Project, srsRAN 4G,
  UERANSIM, Open5GS, and OpenAirInterface (OAI).

## Tests

- Tests use `ue_add_gtest` with `ue` plus exactly one area label; `tsan` or `ue_rtsan` where needed.
- Each test records `OCUDU_TEST_REQUIREMENTS("UE-<plan ID>")` of the issue it verifies.
- Real assertions; no sleeps or wall-clock waits; randomness from `test_rng`.
- Check acceptance evidence (command output or CI logs) for each criterion. For a maintainer-approved partial delivery,
  check that the PR records the outstanding evidence and leaves the issue open.

## Specifications

- Each cited clause exists in the pinned version: `grep` the heading in `../ocudu-ue-specs/text/`.
- Equations and figures were read in the PDF, not from `text/`.
- No specification prose, tables or ASN.1 copied (`docs/ue/specs.md`).

## CI

- `UE tests (gcc)`, `UE tests (clang)`, and `UE lint` from [UE pull request](../../../../.github/workflows/ue_pr.yml)
  succeeded on the head commit, alongside `C/C++ CI` and `UE quality check`. Check with:
  `gh api repos/FregataOrg/ocudu-ue/commits/<sha>/check-runs --jq '.check_runs[] | [.name,.conclusion] | @tsv'`.
- For a failure, read the job log (`gh api repos/FregataOrg/ocudu-ue/actions/jobs/<id>/logs`) and separate code faults
  from infrastructure (runner, mirror, cache) before asking the implementer to change anything.
