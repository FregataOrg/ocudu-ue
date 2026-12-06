# UE contribution workflow

1. Start issue work with a GitHub issue that gives the implementation plan and acceptance criteria.
2. Create a branch from `main` and implement one issue per pull request. Keep pull requests without an issue, such as
   upstream syncs and story updates, to one topic each. Follow the layout in [ADR 0002](adr/0002-repo-layout.md).
3. Run the tests and lint checks that apply to the change. See [Testing the UE](testing.md) and [CI](ci.md).
4. Open a pull request with the [PR template](../../.github/PULL_REQUEST_TEMPLATE.md) and record the verification
   results. Link an issue with `Closes #<issue-number>` when the pull request resolves one. For changes outside UE
   paths, use separate commits, apply `type:upstream`, and state whether the changes are meant for upstream. Keep
   `.gitlab*` untouched. See [ADR 0001](adr/0001-ocudu-baseline.md).
5. Get lead review and human review, and verify that CI passes. The maintainer uses a merge commit for every pull
   request.

## Branch names

Use `ue/<plan-id-lowercase>-<short-slug>` for UE issues, for example `ue/prep-17-pr-template-rules`. Use
`ue/story-<topic>` for updates to [the project story](story.md). For upstream synchronisation, use
`upstream/merge-<short-sha>` as the branch name and `upstream: merge ocudu dev <short-sha>` as the pull request title
per [ADR 0001](adr/0001-ocudu-baseline.md).

## Commit subjects

Use `component: brief change description`. Write the entire subject in lowercase, keep it to at most 50 characters, and
omit the trailing period. GitHub-generated `Merge pull request #N ...` commits and merge commits that bring `main` into
a topic branch are exempt from the lowercase and length rules.

- Use `ue_<area>` for a specific UE area, for example `ue_mac`, `ue_rrc`, `ue_support` or `ue_stack`.
- Use `ue` for cross-area UE changes and `nas` for the shared NAS codec.
- Use `ci`, `docs`, `docker` or `cmake` for those parts of the tree.
- Separate multiple components with a comma and a space, as in `ue_mac, ue_rrc: update setup handling`.
- Reserve `upstream:` for upstream synchronisation. Choose a component that describes the change for fork-only edits,
  even when the PR carries `type:upstream`.

## DCO sign-off

UE pull requests in this fork do not require a Developer Certificate of Origin (DCO) `Signed-off-by` trailer. AI agents
must never add `Signed-off-by` or run `git commit -s`. Only the named human contributor may add `Signed-off-by` for
changes they personally certify.

AI-assisted commits carry the attribution trailer required by the environment, either `Assisted-by:` or
`Co-Authored-By:`.

Under [ADR 0001](adr/0001-ocudu-baseline.md), human contributors prepare separate patches for upstream OCUDU. They can
use the pull request's `References consulted` and [clean-room record](clean-room.md#pull-request-requirements) to review
and certify the changes before adding their own `Signed-off-by`. For AI-assisted upstream patches, include
`Assisted-by: <Model> (<Vendor>)` alongside the human sign-off per upstream rules.
