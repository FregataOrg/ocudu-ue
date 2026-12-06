# C++ guidelines

## Code comments

Follow [docs/agents/code_comments.md](docs/agents/code_comments.md).

## Configuration Types

- prefer strong-types over raw integers for config parameters that represent time. Use chrono types like
  std::chrono::milliseconds by default, or custom enum classes if the user requests it.

<!-- markdownlint-disable MD025 -->

# OCUDU UE

This repository is a fork of OCUDU that adds a 5G NR SA UE. The gNB code is upstream OCUDU; keep it unchanged unless an
issue says otherwise. Start from [docs/ue/README.md](docs/ue/README.md).

Use the [UE development guide](docs/agents/ue_development.md) as the authoritative guide for implementing a UE issue.

- Work: the GitHub issue defines scope, plan and acceptance criteria; the ADRs in [docs/ue/adr/](docs/ue/adr/) define
  layout and rules. Follow the [UE workflow](docs/ue/workflow.md) and use the
  [pull request template](.github/PULL_REQUEST_TEMPLATE.md) for each issue. Include "Spec interpretation notes" and
  "References consulted". Pull requests are merged with a merge commit.
- Layout and naming: [ADR 0002](docs/ue/adr/0002-repo-layout.md). UE code goes to `include/ocudu/ue/<area>` and
  `lib/ue/<area>`, namespace `ocudu::oue`, targets `ocudu_ue_<area>`. Exception: the shared NAS 5GS codec goes to
  `include/ocudu/nas` and `lib/nas`, namespace `ocudu::nas`, target `ocudu_nas`.
- Baseline and upstream sync: [ADR 0001](docs/ue/adr/0001-ocudu-baseline.md). A change outside the UE paths goes in its
  own commit, and the pull request carries the label `type:upstream` and says whether the change is meant for upstream.
  Never edit `.gitlab*`.
- License and clean room: BSD-3-Clause-Open-MPI with SPDX metadata (`reuse lint` must pass). Follow the
  [clean-room policy](docs/ue/clean-room.md) for any project without a confirmed compatible permissive license, including
  GPL, AGPL, LGPL, the OAI Public License and unlicensed projects. Read restricted implementations only to resolve a
  specification clause. Never copy or translate their code, comments, identifiers, table layouts or file structure.
  List every file read under "References consulted". Run restricted binaries only as external test processes.
- Specifications: private repository, cloned to `../ocudu-ue-specs`; follow [docs/ue/specs.md](docs/ue/specs.md). Cite
  the clause, describe requirements in your own words, and never copy specification prose, tables or ASN.1 into this
  repository.
- Project lead and issue authoring: the skills `.claude/skills/ue-lead/` and `.claude/skills/ue-issue/` (other agents
  read their `SKILL.md` directly); the reasoning behind the plan in [docs/ue/story.md](docs/ue/story.md); issue
  templates in `.github/ISSUE_TEMPLATE/`.
- Background: the initial plan and audits are in [docs/ue/planning/](docs/ue/planning/README.md). They are historical
  inputs; issues and ADRs win where they disagree.
