# UE contribution workflow

1. Start with a GitHub issue that gives the implementation plan and acceptance criteria.
2. Create a branch from `main` and implement one issue per pull request. Follow the layout in
   [ADR 0002](adr/0002-repo-layout.md).
3. Run the tests and lint checks that apply to the change. See [Testing the UE](testing.md) and [CI](ci.md).
4. Open a pull request with the [PR template](../../.github/PULL_REQUEST_TEMPLATE.md), link the issue with
   `Closes #<issue-number>`, and record the verification results. For changes outside UE paths, use separate commits,
   apply `type:upstream`, and state whether the changes are meant for upstream. Keep `.gitlab*` untouched. See
   [ADR 0001](adr/0001-ocudu-baseline.md).
5. Get human review and verify that CI passes. The maintainer uses a merge commit for every pull request.

## Branch names

Use `ue/<plan-id-lowercase>-<short-slug>` for UE issues, for example `ue/prep-17-pr-template-rules`. Use
`upstream/merge-<short-sha>` for upstream synchronisation per [ADR 0001](adr/0001-ocudu-baseline.md).

## Commit subjects

Use `component: brief change description`. Write the entire subject in lowercase, keep it to at most 50 characters, and
omit the trailing period.

- Use `ue_<area>` for a specific UE area, for example `ue_mac`, `ue_rrc`, `ue_support` or `ue_stack`.
- Use `ue` for cross-area UE changes and `nas` for the shared NAS codec.
- Use `ci`, `docs`, `docker` or `cmake` for those parts of the tree.
- Separate multiple components with a comma and a space, as in `ue_mac, ue_rrc: update setup handling`.
- Reserve `upstream:` for upstream synchronisation merges with the subject `upstream: merge ocudu dev <short-sha>`.
  Choose a component that describes the change for fork-only edits, even when the PR carries `type:upstream`.

## DCO sign-off

UE pull requests in this fork do not require a Developer Certificate of Origin (DCO) `Signed-off-by` trailer. AI agents
implement issues and cannot legally sign off on the DCO. This fork uses merge commits, while upstream OCUDU uses
fast-forward merges with DCO sign-off.

Include an `Assisted-by:` trailer on AI-assisted commits, for example `Assisted-by: OpenAI Codex` or
`Assisted-by: Claude Code`. Human contributors prepare patches proposed to upstream OCUDU separately and add their DCO
`Signed-off-by` and, for AI-assisted patches, `Assisted-by:` per upstream rules and
[ADR 0001](adr/0001-ocudu-baseline.md).
