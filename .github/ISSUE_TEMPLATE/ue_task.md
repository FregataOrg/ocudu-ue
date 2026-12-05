---
name: UE task
about: An implementable UE issue (one issue, one pull request). Format of the ue-issue skill.
title: "[PLAN-ID] Imperative title"
labels: ["agent-ready"]
---

## Summary

<!-- One or two sentences: what this issue delivers. -->

## Context

<!-- Optional. Facts an implementer needs and cannot find quickly: relevant in-tree code, earlier decisions,
pitfalls. Delete this section if empty. -->

## Implementation plan

1. <!-- Concrete step with paths, classes and functions as they exist in the tree. -->
2. <!-- ... -->
3. Tests: <!-- what each test checks; labels from docs/ue/testing.md; requirement tag UE-PLAN-ID. -->

## In-tree code to reuse or mirror (same license, free to reuse)

- `path/or/target`

## Spec references

- TS NN.NNN §X.Y.Z (clause title)

Versions are pinned in `docs/ue/spec-baseline.md`. If a clause number does not match the pinned version, find the clause
by title and note it in the PR.

## Reference implementations (read-only)

- <!-- Project and path; delete this section if none. -->

Read these only to confirm how the specification is interpreted, after reading the spec clauses. Do not copy or
translate code, comments, identifiers, tables or file structure from AGPL/GPL projects. Write your understanding as
'Spec interpretation notes' in the PR and list every external file you opened under 'References consulted'. See
`docs/ue/clean-room.md`.

## Out of scope

<!-- What this issue does not do, and where it is done instead. Delete this section if empty. -->

## Acceptance criteria

- [ ] <!-- Checkable with a command, for example `ctest --preset ue-asan -L '^ue_mac$'` passes. -->

## Dependencies

Blocked by (all must be closed before starting):

- #NN

## Definition of Done

- [ ] All acceptance criteria met; PR CI green
- [ ] Only files in scope changed (changes outside UE paths are justified in the PR)
- [ ] New files carry the SPDX header from `docs/ue/licensing.md`; `clang-format` applied
- [ ] Tests are deterministic (no sleeps) and contain real assertions
- [ ] PR uses the template: `Closes` this issue, spec clauses implemented, references consulted (or `none`)

---

Plan ID: `PLAN-ID` · Paths follow the default layout of the repository-layout ADR (#4); if a path, class name or
signature mentioned above does not match the tree, trust the tree and say so in the PR. Stop and ask in this issue when
the spec is ambiguous or the acceptance criteria cannot be met.
