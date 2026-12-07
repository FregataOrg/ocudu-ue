# ADR 0001: OCUDU baseline and upstream synchronisation

- Status: accepted
- Date: 2026-12-02
- Issue: #3

## Context

The OCUDU UE is developed in-tree, on top of a copy of the OCUDU RAN repository. Every UE component builds against the
OCUDU libraries in this tree, so the tree revision decides which interfaces, test doubles and fixes the UE sees. The
upstream project keeps moving, and the UE needs a rule for when and how its changes come in.

Upstream facts, as of 2026-12-02:

- Primary repository: <https://gitlab.com/ocudu/ocudu.git>. Read-only GitHub mirror: <https://github.com/ocudu/ocudu>.
- Branches: `dev` (development, default) and `main`. Release tags: `release_YY_MM` (for example `release_26_10`).
- Releases are published in April and October. Release 26.10 is tag `release_26_10` at `e0db566a` (commit 2026-09-30,
  announced 2026-10-08).

## Decision

### Baseline

The baseline is upstream `dev` at `690d1c25fc32053fec330b2c382571a95b66524f` (authored 2026-11-06, committed
2026-11-12), the first commit of this repository's `main`.

The 26.10 release tag is not used. `690d1c25` is 939 commits after `release_26_10`; about 2000 files differ in substance
and 388 files were added. Among them is the PHY dummy FAPI adaptor (`lib/fapi_adaptor/phy_dummy/`, added 2026-10-16),
which the virtual L1 of Phase 1 builds on.

Version facts that other documents rely on:

- `CHANGELOG` and `cmake/modules/version.cmake` still report 26.10.0 on this baseline.
- `lib/asn1/rrc_nr` is generated from TS 38.331 v18.8.0 (header of `include/ocudu/asn1/rrc_nr/rrc_nr.h`). The
  specification baseline pins TS 38.331 to this version.

### Synchronisation

Upstream changes enter `main` only through a pull request that merges an upstream `dev` commit:

- Title: `upstream: merge ocudu dev <short-sha>`.
- Branch: `upstream/merge-<short-sha>`.
- Merge method: merge commit, as for every pull request in this repository.
- Both the [UE pull request](../../../.github/workflows/ue_pr.yml) and
  [UE quality check](../../../.github/workflows/ue_quality.yml) workflows must pass. Conflicts are resolved in that pull
  request, and the description lists them.

A merge is triggered when either of these happens:

- The impact assessment of upstream changes flags a change the UE needs (a fix, an interface the UE uses, a test
  double).
- Upstream publishes a release tag (the next one is 27.04). At least one merge happens per release.

Procedure:

```bash
git remote add upstream https://github.com/ocudu/ocudu   # once
git fetch upstream dev
git switch -c upstream/merge-<short-sha> origin/main
git merge --no-ff <sha>                                  # resolve conflicts, keep upstream code unchanged
```

Monitoring of upstream `dev` and the impact assessment on open issues run outside this repository. The repository keeps
only what is directly related to building and testing the UE. Every push runs the full OCUDU build and test suite
(`.github/workflows/ccpp.yml`); external automation can start it, and the UE workflows, through `workflow_dispatch`. See
[ci.md](../ci.md).

### Modifications to OCUDU code

- UE work does not change files outside the UE paths (see ADR 0002) unless the issue says so.
- An unavoidable change to OCUDU code goes in its own commit, and the pull request carries the label `type:upstream`, so
  it can be proposed upstream. Larger upstream proposals follow the upstream contributing guide (issue, or OCUDU
  Improvement Proposal).
- A change to a shared file that only serves this fork (for example the UE section of `AGENTS.md` or a shared workflow
  such as `.github/workflows/ccpp.yml`) follows the same rule; the pull request says that it is not meant for upstream.
  Files that only the UE uses (`docs/ue/`, `.github/workflows/ue_*.yml`) need no label.
- `.gitlab/`, `.gitlab-ci.yml` and other upstream tooling stay untouched, so upstream merges apply cleanly.

## Consequences

- The baseline is not a release. Statements such as "OCUDU 26.10" in documentation refer to the version string only;
  documents cite the commit when precision matters.
- Each upstream merge can change interfaces the UE uses. The pull request description states which UE code was adapted.
- Upstream merges `dev` with fast-forward merges and requires DCO sign-off. This repository uses merge commits; the
  history of `main` therefore differs from upstream after the first UE commit, and changes proposed upstream are
  prepared as separate patches.
