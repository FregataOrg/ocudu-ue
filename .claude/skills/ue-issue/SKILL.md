---
name: ue-issue
description:
  Write or revise issues of the OCUDU UE project in FregataOrg/ocudu-ue in the house format (plan ID, sections, labels,
  dependencies, verified spec clauses). Use when creating a new UE issue, splitting or updating an existing one, or
  recording the outcome of a design decision in the affected issues.
---

# Write and revise UE issues

The GitHub issue is the only source of truth for a plan. An implementer, often a smaller model, works from the issue
alone, so it states exactly what to build, where, how to test it and how to know it is done. Issues are written in
English.

The archived generator in `docs/ue/planning/issue_generator/` created the first 154 issues; do not run it.

## Format

- Implementable issue: `.github/ISSUE_TEMPLATE/ue_task.md`. Design question: `.github/ISSUE_TEMPLATE/ue_design.md`. Use
  the body below the front matter, replace the `<!-- ... -->` guidance and the `NN` placeholders, keep the section
  headings and their order, and delete the optional sections that are empty (Context, In-tree code, Spec references,
  Reference implementations, Out of scope).
- Title: `[<PLAN-ID>] <Imperative title>`; design issues `[<PLAN-ID>] Design: <topic>`.
- Plan ID: the milestone prefix and the next free number of that milestone. Prefixes: `PREP`, `P0`, `P1A`, `P1B`, `P1C`,
  `P2A`, `P2B`, `P3`. Find the highest number in use:

  ```sh
  gh api "repos/FregataOrg/ocudu-ue/issues?state=all&milestone=<n>&per_page=100" \
    --jq '.[] | select(.pull_request == null) | .title' | grep -o '^\[P1A-[0-9]*\]' | sort -V | tail -1
  ```

- The plan ID never changes, even if the issue moves to another milestone. Tests record `UE-<PLAN-ID>`
  (`docs/ue/testing.md`).

## Content rules

- Summary: what the issue delivers, in one or two sentences.
- Implementation plan: numbered, imperative steps with real paths, classes and functions. Check names in the tree before
  writing them; follow ADR 0002 for new ones. The last step lists the tests and what each checks.
- Acceptance criteria: checkable with a command or an observable result, for example
  `ctest --preset ue-asan -L '^ue_mac$'` passes. Use the labels of `docs/ue/testing.md`.
- Spec references: `TS <number> §<clause> (<title>)`. Verify every clause against the heading in
  `../ocudu-ue-specs/text/` (`grep -n "^ *5\.3\.3 " <file>`); read equations and figures in the PDF. Follow the citing
  rules of `docs/ue/specs.md`: no copied prose, tables or ASN.1.
- Reference implementations: only when interpreting a clause is hard; name the project and path, keep the clean-room
  paragraph of the template.
- Scope: an issue fits one pull request (`size:S` under a day, `size:M` one to three days, `size:L` may need several PRs
  and should usually be split).

## Labels and milestone

| Group     | Labels                                                                                                                      |
| --------- | --------------------------------------------------------------------------------------------------------------------------- |
| Readiness | `agent-ready` or `needs-design`; `blocked` with a comment giving the reason                                                 |
| Phase     | `phase:prep`, `phase:0`, `phase:1a`, `phase:1b`, `phase:1c`, `phase:2a`, `phase:2b`, `phase:3`                              |
| Type      | `type:feature`, `type:test`, `type:infra`, `type:docs`, `type:research`, `type:upstream`                                    |
| Layer     | `layer:<area>` (build, ci, phy, rf, mac, rlc, pdcp, sdap, rrc, nas, security, usim, os-if, l1-l2-if, virtual-l1, test-mode) |
| Reuse     | `reuse:as-is`, `reuse:adapt`, `reuse:new`                                                                                   |
| Size      | `size:S`, `size:M`, `size:L`                                                                                                |
| Spec      | `spec:<number>` for each specification the issue implements (for example `spec:38.321`)                                     |
| Reference | `ref:srsue`, `ref:ueransim`, `ref:open5gs` when the issue names that project                                                |

List the existing labels with `gh api "repos/FregataOrg/ocudu-ue/labels?per_page=100" --jq '.[].name'`; create a new
`spec:` label only when the specification is not yet labelled. Set the milestone that matches the plan ID prefix.

## Dependencies

- "Blocked by" lists only issues that must be closed before work can start. Write `None.` when there are none.
- No cycles: before adding a dependency, check that the other issue does not depend, directly or transitively, on this
  one.
- When the issue changes an entry dependency, a design gate or the longest chain of a milestone, update
  `.claude/skills/ue-lead/references/milestones.md` in the next lead PR.

## Creating and revising

```sh
R=repos/FregataOrg/ocudu-ue
gh api -X POST $R/issues -f title="[P1A-32] ..." -F body=@body.md -F milestone=<n> \
  -f 'labels[]=agent-ready' -f 'labels[]=phase:1a' -f 'labels[]=type:feature' -f 'labels[]=size:S'
gh api $R/issues/<n> --jq .body > body.md      # revise: fetch, edit, patch
gh api -X PATCH $R/issues/<n> -F body=@body.md
```

- When revising, keep checked boxes, and add a comment on the issue that says what changed and why.
- When a design decision lands, update every affected issue, link the record (ADR or document), and move `needs-design`
  to `agent-ready` where the issue becomes implementable.
- When splitting, create the new issues first, then rewrite the original as the first part and link the rest.
