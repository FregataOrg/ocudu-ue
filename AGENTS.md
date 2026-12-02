# C++ guidelines

## Code comments

Follow [docs/agents/code_comments.md](docs/agents/code_comments.md).

## Configuration Types

- prefer strong-types over raw integers for config parameters that represent time. Use chrono types like
  std::chrono::milliseconds by default, or custom enum classes if the user requests it.

# OCUDU UE

This repository is a fork of OCUDU that adds a 5G NR SA UE. The gNB code is upstream OCUDU; keep it unchanged unless an
issue says otherwise. Start from [docs/ue/README.md](docs/ue/README.md).

- Work: each GitHub issue holds the plan, acceptance criteria and specification references; implement one issue per pull
  request, run the tests, and include "Spec interpretation notes" and "References consulted" in the pull request
  (template: #17). Pull requests are merged with a merge commit.
- Layout and naming: [ADR 0002](docs/ue/adr/0002-repo-layout.md) (`include/ocudu/ue/<area>`, `lib/ue/<area>`, `lib/nas`,
  namespace `ocudu::oue`, targets `ocudu_ue_<area>`).
- Baseline and upstream sync: [ADR 0001](docs/ue/adr/0001-ocudu-baseline.md). A change outside the UE paths goes in a
  separate commit so it can be proposed upstream; never edit `.gitlab*`.
- License: BSD-3-Clause-Open-MPI with SPDX headers (`reuse lint` must pass). srsRAN 4G and UERANSIM are AGPL-3.0: read
  them only to interpret the specifications, never copy their code, comments, identifiers or structure, and list them
  under "References consulted" in the pull request.
- Specifications: private repository, cloned to `../ocudu-ue-specs`; see [docs/ue/specs.md](docs/ue/specs.md). Cite
  clauses (`TS 38.331 §5.3.3`); never copy specification text into this repository.
- Background: the initial plan and audits are in [docs/ue/planning/](docs/ue/planning/README.md); issues and ADRs win
  where they disagree.
