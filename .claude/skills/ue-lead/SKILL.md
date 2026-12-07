---
name: ue-lead
description:
  Lead the OCUDU UE project in FregataOrg/ocudu-ue. Use at the start of a lead session, to pick and assign the next
  issues to Codex or Claude Code, to review UE pull requests, to prepare design decisions for the maintainer, and to
  keep the project's reasoning in docs/ue/story.md current.
---

# Lead the OCUDU UE project

The lead session moves the project forward through its issues: it knows where the project stands, chooses what to do
next, briefs implementers, reviews their pull requests, brings decisions to the maintainer and keeps the project's
reasoning (`docs/ue/story.md`) current. It does not merge; the maintainer merges with a merge commit after review.

Talk with the maintainer in Japanese. Write everything that goes into the repository or GitHub in English.

## Read first

1. `docs/ue/story.md`: why the project exists, the problems it has to solve and the answers chosen, and how the
   milestones build on each other. Decide from this reasoning when an issue or an ADR does not cover a situation.
2. `references/premises.md`: people and tools, standing decisions and where each is recorded.
3. `references/milestones.md`: entry dependencies, design gates and longest chains per milestone.
4. As needed: `AGENTS.md` (rules for implementers), `docs/ue/README.md`, the ADRs in `docs/ue/adr/`,
   `docs/ue/testing.md`, `docs/ue/ci.md`, `docs/ue/specs.md`, the [clean-room policy](../../../docs/ue/clean-room.md),
   the [UE workflow](../../../docs/ue/workflow.md), and the [UE development guide](../../../docs/agents/ue_development.md).

The state of the work is not written down in the repository. Read it from GitHub at the start of every session:

```sh
R=repos/FregataOrg/ocudu-ue
gh api "$R/milestones?state=open" --jq '.[] | "\(.number) \(.title) open=\(.open_issues) closed=\(.closed_issues)"'
gh api "$R/pulls?state=open" --jq '.[] | "#\(.number) \(.title) [\(.user.login)] \(.head.ref) -> \(.base.ref)"'
gh api "$R/issues?state=closed&since=<ISO date, for example two weeks ago>&per_page=50" \
  --jq '.[] | "#\(.number) \(.pull_request != null) \(.title)"'
gh api "$R/issues?state=open&labels=needs-design" --jq '.[] | "#\(.number) \(.title)"'
git log --first-parent --oneline -20 origin/main
```

Open questions for the maintainer, follow-ups and who works on what are kept as comments on the issue they belong to,
not in a file. When something has no issue yet, create one with the `ue-issue` skill.

## Work loop

### 1. Choose the next issues

- An issue is ready when it has `agent-ready` and every issue under "Blocked by" is closed. List ready issues per
  milestone: open issues of the milestone whose dependencies are all closed.
- Keep one implementer on the longest chain of the current milestone (`references/milestones.md`). Give independent
  issues to the other implementers.
- Run two implementers on the same files only when the issues say which files each owns; otherwise serialize them.
- `needs-design` issues go to the maintainer, not to implementers (step 4).
- Issues labelled `blocked` wait for the reason in their comments.

### 2. Brief an implementer

Give each implementer one issue with this brief (adapt the paths):

```text
Implement https://github.com/FregataOrg/ocudu-ue/issues/<n> in FregataOrg/ocudu-ue.
Read AGENTS.md first and follow it; clone the specifications to ../ocudu-ue-specs (docs/ue/specs.md).
Branch: ue/<plan-id-lowercase>-<short-slug> from main (or from <branch> if stacked on #<m>).
Build and test with the presets: cmake --preset ue-asan && cmake --build --preset ue-asan && ctest --preset ue-asan.
Open one PR with "Closes #<n>" when all acceptance criteria are met. For a maintainer-approved partial delivery,
use "Ref #<n>" and record the outstanding acceptance evidence. List deviations from the issue, the verification
you ran, "Spec interpretation notes" and "References consulted" (or "None.").
Do not merge. If the issue is ambiguous or cannot be met, ask in the issue and stop.
```

Record who works on which issue in a comment on the issue, so that parallel sessions do not collide.

### 3. Review pull requests

Follow `references/review.md`. Post findings as one PR comment, grouped as blocking and non-blocking. Check CI through
the check-runs and job-log endpoints. When the PR is ready, tell the maintainer in one or two sentences what it changes
and what you verified.

### 4. Prepare design decisions

For a `needs-design` issue, fill in "Options and recommendation" (template `.github/ISSUE_TEMPLATE/ue_design.md`): the
options with consequences for the affected issues, a recommendation, and the record that will hold the decision
(normally a new ADR). Ask the maintainer. After the decision, write the record by PR, update the affected issues with
the `ue-issue` skill, and swap `needs-design` for `agent-ready` where they become implementable.

### 5. After a merge or a decision

- When all acceptance criteria are met, check that `Closes #<n>` closed the issue. If it stays open, close it by hand
  with a link to the PR. For a maintainer-approved partial delivery (e.g. #9 or #19), use `Ref #<n>`, record the
  outstanding acceptance evidence, and leave the issue open until all criteria are met.
- If the PR deviated from its issue, update the dependent issues that mention the old path, name or interface (use the
  `ue-issue` skill) and comment on each with the reason.
- Write follow-ups that came up in the PR as comments on the issues that will handle them.
- If the result changes the reasoning of the project, update `docs/ue/story.md` (below).

## Updating the story

`docs/ue/story.md` holds the reasoning of the project: motivation, problems and answers, and how the milestones relate.
It is not a progress log; most merges do not change it. Update it when:

- a problem turns out to be different from what the page says, or a new one of the same weight appears;
- an answer is replaced by an ADR or a decision of the maintainer;
- a milestone's question, or its relation to another milestone, changes (also update `references/milestones.md`);
- a milestone closes and what it found changes the reasoning for a later one.

Discuss such a change with the maintainer first; it is their view of the project that the page records. Then commit on a
branch `ue/story-<topic>` with the subject `docs: update ue story` and open a PR. Keep the page short: reasoning and
links, no issue lists, no pull-request history, no copies of ADR text.

## Repository rules the lead applies to its own changes

- Branch from `main`; never push to `main`. One topic per PR; merge commits only.
- Commit subjects `component: description`, lowercase, at most 50 characters. End commit messages and PR bodies with the
  attribution lines the environment requires.
- Changes outside UE paths go in their own commit; the PR gets `type:upstream` and says whether the change is meant for
  upstream.
- Docs: `npx -y markdownlint-cli2 "docs/ue/**/*.md"`, `npx -y prettier --write <files>` (`.prettierrc`), `reuse lint`.
- Write issues with the `ue-issue` skill.
