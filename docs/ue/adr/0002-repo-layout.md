# ADR 0002: Repository layout, namespaces and naming for UE code

- Status: accepted
- Date: 2026-12-02
- Issue: #4

## Context

UE code lives in the same tree as OCUDU (see ADR 0001), so it must follow the upstream conventions and must not collide
with existing names. A survey of the tree and of the upstream developer guide found:

- Every product has a public header area `include/ocudu/<product>/` mirrored one to one by `lib/<product>/` (`cu_cp`,
  `cu_up`, `du`). Private headers sit next to the sources in `lib/`.
- A product has its own namespace inside `ocudu`, equal to the name of its binary: `ocucp`, `ocuup`, `odu`. They appear
  to derive from the srsRAN names `srs_cu_cp`, `srs_cu_up`, `srs_du`; upstream documents no rationale. Reused layers
  (phy, mac, rlc, pdcp, ...) stay in namespace `ocudu`.
- A second top-level include directory (anything other than `include/ocudu/`) has no precedent.
- `ocudu::ue` is taken: `class ocudu::ue` exists in `lib/scheduler/ue_context/ue.h`.
- Many `ue` names already belong to the gNB side: `lib/rrc/ue/` is the per-UE RRC of the CU-CP; CMake targets `du_ue`,
  `ue_sched`, `ocudu_ue_location_manager`, `ocudu_ue_security_manager`; classes `rrc_ue`, `ue_manager`, `ue_context`.
- Library targets follow `ocudu_<area>[_<sub>]`; test labels are set per directory.

## Decision

### Directories

| Content                                           | Path                                |
| ------------------------------------------------- | ----------------------------------- |
| Public headers                                    | `include/ocudu/ue/<area>/`          |
| Sources and private headers                       | `lib/ue/<area>/`                    |
| NAS 5GS codec (shared)                            | `include/ocudu/nas/`, `lib/nas/`    |
| Application                                       | `apps/ue/` (binary `oue`)           |
| Unit tests                                        | `tests/unittests/ue/<area>/`        |
| Pairwise UE/gNB L2 loopback tests (`ue_loopback`) | `tests/unittests/ue/loopback/`      |
| Integration and E2E tests                         | `tests/integrationtests/ue/`        |
| Test doubles shared by tests                      | `tests/test_doubles/ue/`            |
| Fuzzers                                           | `tests/fuzz/ue/<area>/`             |
| Documentation                                     | `docs/ue/` (ADRs in `docs/ue/adr/`) |

Areas under `ue/`: `l1_l2`, `virtual_l1`, `phy`, `mac`, `rlc`, `pdcp`, `sdap`, `rrc`, `nas`, `security`, `usim`, `gw`,
`stack`, `support`.

The NAS 5GS codec is a protocol area of its own, like `asn1`, because the UE and the test peers (fake AMF, fuzzers)
share it. The UE-side NAS state machines (5GMM, 5GSM) live in `lib/ue/nas/`.

Tests are grouped by layer, never by phase.

### Namespaces

- UE-specific code: `ocudu::oue`, the product namespace, equal to the binary name `oue` (srsRAN 4G named its UE `srsue`;
  the upstream renaming rule turns `srs` into `o`).
- NAS codec: `ocudu::nas`.
- Block style: `namespace ocudu::oue {` closed by `} // namespace ocudu::oue`, as in most of `include/ocudu/cu_cp` and
  `lib/cu_cp`. A file that also needs another namespace opens it as a separate block.
- `.cpp` files follow the upstream code guide: `using namespace` after the includes instead of a namespace block around
  the definitions; never `using namespace` in a header.

### CMake targets and test labels

- Library targets: `ocudu_ue_<area>` (for example `ocudu_ue_mac`, `ocudu_ue_rrc`); the NAS codec is `ocudu_nas`.
- A UE target name must not be a prefix of an existing target or differ from it only by a suffix. Example: the UE key
  derivation library is `ocudu_ue_kdf`, not `ocudu_ue_security`, because `ocudu_ue_security_manager` exists.
- Test labels: every UE test gets `ue` plus one area label; the labels are defined in [testing.md](../testing.md).

### Class and file names

- UE-side classes use names that the gNB side does not use. Never reuse `rrc_ue`, `ue_manager`, `ue_context`, `du_ue`;
  use for example `ue_rrc_entity`, `ue_nas_5gmm`, `ue_mac_ra_procedure`.
- Upstream conventions apply unchanged: snake_case file names, `#pragma once`, interfaces and factories in `include/`,
  `*_impl` and private headers in `lib/`, `*_factory.h` / `*_factories.h`, comments per `docs/agents/code_comments.md`,
  and the layer rules of the upstream developer guide (decide the layer before writing code).

## Consequences

- Existing gNB code and UE code can be built in the same tree without name clashes.
- The issues of the project use these paths and names; an issue that disagrees with this ADR is corrected, not the ADR,
  unless the ADR is amended first.
- Proposing the UE upstream would follow the same structure as the other products; upstream would treat it as a new
  major subsystem (OCUDU Improvement Proposal).
