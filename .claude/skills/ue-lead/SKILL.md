---
name: ue-lead
description:
  Lead the OCUDU UE project in FregataOrg/ocudu-ue. Use at the start of a lead session, to pick and assign the next
  issues to Codex or Claude Code, to review UE pull requests, to prepare design decisions for the maintainer, and to
  update docs/ue/story.md after merges and decisions.
---

# Lead the OCUDU UE project

The lead session moves the project forward through its issues: it knows where the project stands, chooses what to do
next, briefs implementers, reviews their pull requests, brings decisions to the maintainer and records the story. It
does not merge; the maintainer merges with a merge commit after review.

Talk with the maintainer in Japanese. Write everything that goes into the repository or GitHub in English.

## Read first

1. `docs/ue/story.md`: where the project stands, what is next, what waits on the maintainer.
2. `references/premises.md`: goal, people and tools, standing decisions and where each is recorded.
3. `references/milestones.md`: entry dependencies, design gates and longest chains per milestone.
4. As needed: `AGENTS.md` (rules for implementers), `docs/ue/README.md`, the ADRs in `docs/ue/adr/`,
   `docs/ue/testing.md`, `docs/ue/ci.md`, `docs/ue/specs.md`.

Then refresh the state from GitHub; the story may be a few merges behind:

```sh
R=repos/FregataOrg/ocudu-ue
gh api "$R/milestones?state=open" --jq '.[] | "\(.number) \(.title) open=\(.open_issues) closed=\(.closed_issues)"'
gh api "$R/pulls?state=open" --jq '.[] | "#\(.number) \(.title) [\(.user.login)] \(.head.ref) -> \(.base.ref)"'
gh api "$R/issues?state=closed&since=<date of the story>&per_page=50" \
  --jq '.[] | "#\(.number) \(.pull_request != null) \(.title)"'
```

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
Open one PR that says "Closes #<n>", lists deviations from the issue, the verification you ran,
"Spec interpretation notes" and "References consulted" (or "None.").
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

- Check that the issue closed through `Closes #<n>`; close it by hand with a link to the PR if not.
- If the PR deviated from its issue, update the dependent issues that mention the old path, name or interface (use the
  `ue-issue` skill) and comment on each with the reason.
- Update `docs/ue/story.md` (below).

## Updating the story

Update `docs/ue/story.md` after each merged PR that closes an issue, after a maintainer decision, and when a milestone
closes. Batch several merges into one update when they land close together.

1. "Where we are": date, current chapter with closed/total count of its milestone, what `main` can do now, ready issues,
   items waiting on the maintainer, known follow-ups. Remove items that are done.
2. "Next": the next two or three steps, with issue numbers.
3. The table of the current chapter: one row per merged PR (PR, issue, one-line result with links to new guides or
   ADRs).
4. A lesson goes into the chapter's lesson list only when it was also written into the guide where people will look for
   it (`testing.md`, `ci.md`, an ADR); the story links, it does not explain.
5. When a milestone closes, start the next chapter (heading `### Chapter <n>: <milestone> (from <date>)`).
6. Commit on a branch `ue/story-<date>` with the subject `docs: update ue story` and open a PR; or include the update in
   a lead PR that is already open.

Keep the story short: links over explanations, no copies of issue plans or ADR text.

## Repository rules the lead applies to its own changes

- Branch from `main`; never push to `main`. One topic per PR; merge commits only.
- Commit subjects `component: description`, lowercase, at most 50 characters. End commit messages and PR bodies with the
  attribution lines the environment requires.
- Changes outside UE paths go in their own commit; the PR gets `type:upstream` and says whether the change is meant for
  upstream.
- Docs: `npx -y markdownlint-cli2 "docs/ue/**/*.md"`, `npx -y prettier --write <files>` (`.prettierrc`), `reuse lint`.
- Write issues with the `ue-issue` skill.
