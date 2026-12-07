# Pull request

<!-- Use `Closes #<issue-number>` when all acceptance criteria are met. For a maintainer-approved partial delivery,
use `Ref #<issue-number>` and record the outstanding acceptance evidence under Verification. -->

## Summary

<!-- Describe what this pull request delivers. -->

## Deviations from the issue

<!-- Trust the tree when the issue names a path, symbol or signature that differs from it. List any deviations and
explain why. Write `None.` if there are none. -->

## Verification

<!-- List the commands run and their results. Include CI results or links when available. -->

## Spec clauses implemented

<!-- Cite the clauses implemented. Write `None.` if this section does not apply. -->

## Spec interpretation notes

<!-- Required by docs/ue/clean-room.md. Include the pre-implementation notes with clause references and explain the
chosen interpretation in your own words. Write `None.` if this section does not apply. -->

## References consulted

<!-- Required by docs/ue/clean-room.md. List every external implementation file (project, revision and path) and
related page (URL) you read. Include pages opened with web tools, docs read to operate external test tools, and unused
references. Write `None.` if there are none. -->

## Checklist

- [ ] New files have the SPDX headers or REUSE annotations required by `docs/ue/licensing.md`, and `reuse lint` passes.
- [ ] `clang-format` has been applied to changed C/C++ files where applicable.
- [ ] New UE tests use `ue_add_gtest` with one area label and any applicable extra labels. They record the issue with
      `OCUDU_TEST_REQUIREMENTS("UE-<plan ID>")` as described in `docs/ue/testing.md`.
- [ ] Tests are deterministic, use real assertions, and avoid sleeps. List any sleep allow-list exception under
      `Deviations from the issue`. `python3 -B scripts/ue/check_tests.py` passes.
- [ ] If applicable, changes outside UE paths are in separate commits, the PR has `type:upstream`, and its description
      states whether the changes are meant for upstream (ADR 0001).
- [ ] No `.gitlab*` files were changed.
