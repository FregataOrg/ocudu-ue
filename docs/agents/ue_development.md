# OCUDU UE development guide

Use this guide when implementing an OCUDU UE GitHub issue. The issue defines the scope and acceptance criteria.
Where this guide and a linked document disagree, the linked document wins.

## Commits and DCO

The [UE workflow](../ue/workflow.md) is the single source of truth for commit subjects, trailers, and DCO rules.
AI agents must never add `Signed-off-by` or run `git commit -s`.

## Issue to pull request

1. Check that every issue listed under **Blocked by** is closed before starting.
2. Branch from `main` using `ue/<plan-id-lowercase>-<short-slug>`.
3. Implement only the issue scope. Keep gNB code unchanged unless the issue calls for a change.
4. Run the issue's acceptance commands and record the results.
5. Open one PR for the issue using the [PR template](../../.github/PULL_REQUEST_TEMPLATE.md).
   Use `Closes #<issue-number>` when all acceptance criteria are met, or `Ref #<issue-number>` for a maintainer-approved
   partial delivery. Fill in verification, deviations, spec clauses, spec interpretation notes and references consulted.

Follow the tree when issue paths or symbols differ. Note the difference under `Deviations from the issue`.

If the issue calls for a change to a shared file outside UE paths, commit it separately.
Apply `type:upstream` to the PR and state whether the change is meant for upstream. Keep `.gitlab*` untouched.
See [ADR 0001](../ue/adr/0001-ocudu-baseline.md) and the [UE workflow](../ue/workflow.md).

## Layout and naming

| Content | Paths and names |
| ------- | --------------- |
| UE area | Public headers in `include/ocudu/ue/<area>`, sources and private headers in `lib/ue/<area>` |
| UE libraries | Namespace `ocudu::oue`, CMake target `ocudu_ue_<area>` |
| Shared NAS 5GS codec | `include/ocudu/nas`, `lib/nas`, namespace `ocudu::nas`, target `ocudu_nas` |
| UE application | `apps/ue`, binary `oue` |
| Tests and test doubles | `tests/*/ue`, grouped by layer in `tests/*/ue/<area>` subdirectories where applicable |
| Docs, tooling and containers | `docs/ue`, `scripts/ue`, `docker/ue` |

The UE-side NAS state machines live in `lib/ue/nas`.
Avoid gNB class names such as `rrc_ue`, `ue_manager`, `ue_context`, and `du_ue`.
Avoid target names that prefix an existing target. Use `ocudu_ue_kdf` because `ocudu_ue_security` would prefix
`ocudu_ue_security_manager`. See [ADR 0002](../ue/adr/0002-repo-layout.md).

## Build and verify

Run from the repository root. The default preset builds `ue_all` and runs tests labelled `ue`.

```sh
cmake --preset ue-asan
cmake --build --preset ue-asan
ctest --preset ue-asan
```

- Use `ue-tsan` for ThreadSanitizer or `ue-gcov` for GCC coverage in the same three commands.
- Select tests by label from the build directory with an anchored regex such as `ctest -L '^ue_mac$'`.
- Run `python3 -B scripts/ue/check_tests.py` from the repository root.
- Apply `clang-format` to changed C/C++ files. Run `reuse lint` for SPDX metadata.

See [presets](../../CMakePresets.json), [CI](../ue/ci.md), and the [development environment](../ue/dev-environment.md).

## Test rules

- Derive unit tests that need virtual time or executors from
  [`ue_deterministic_test`](../../tests/test_doubles/ue/ue_test_fixture.h).
  Advance virtual time with `advance_ms()` and drain the manual workers with `run_pending()` as needed.
- Register tests with `ue_add_gtest`. Each test gets `ue`, exactly one area label, and any applicable extra labels.
- Tag each test with `OCUDU_TEST_REQUIREMENTS("UE-<plan ID>")` and cite the applicable 3GPP clause for protocol
  behaviour.
- Sleeps are forbidden except for real-time test levels (`e2e-zmq`, `rf`) that require wall-clock time. Add a
  `sleep PATH # reason` entry to the [allow-list](../../scripts/ue/check_tests_allowlist.txt) and record the exception
  under `Deviations from the issue` in the PR.
- Write real assertions. Empty tests and `SUCCEED()`-only tests are forbidden.

See [UE testing](../ue/testing.md).

## Real-time path and reuse

- On the slot path and any other real-time path, never allocate on the heap, take a mutex or other lock, or log through
  a path that allocates. Preallocate outside the real-time path.
- Label tests that exercise a real-time path `ue_rtsan`.
- Reuse in-tree OCUDU types, helpers and public headers. Never duplicate those implementations or include private
  `lib/` headers from non-UE OCUDU libraries.

## Clean-room and specification rules

- Treat any project without a confirmed compatible permissive license as restricted. This includes GPL, AGPL, LGPL,
  the OAI Public License, and unlicensed code. Examples include srsRAN Project, srsRAN 4G, UERANSIM, Open5GS, and OAI.
  srsRAN Project is restricted even though its copyright headers match OCUDU's.
- Read restricted implementations only to resolve a specific clause. Never copy or translate restricted code, comments,
  identifiers, table layouts or file structure. Do not write code from memory of a restricted implementation.
- Run restricted test binaries only as external processes. Never link or vendor them.
- Use the pinned specification versions from the private checkout. Cite the document and clause or table, and describe
  the requirement in your own words. Never copy specification prose, tables or ASN.1 into the repository.
- Before coding protocol behaviour, write **Spec interpretation notes** from the specification. In the PR's
  **References consulted**, list every external implementation file read (project, revision and path) and every related
  page read (URL), including unused references and test tool documentation. Use `None.` for an empty section.

See the [clean-room policy](../ue/clean-room.md), [specification access and citations](../ue/specs.md), and the
[specification baseline](../ue/spec-baseline.md).

## When to stop and ask

Stop and comment in the issue before proceeding when any of these applies.

- The specification is ambiguous.
- You need to edit a file outside UE paths and the issue does not authorize it. See
  [ADR 0001](../ue/adr/0001-ocudu-baseline.md).
- Required OCUDU code exists only in a private `lib/` header (exposing it is a change outside UE paths under ADR 0001).
- A required dependency is missing or broken.
- You cannot meet an acceptance criterion.

## Deferred topics

Leave these out of scope until the maintainer opens issues for them. GPU/FPGA offload, 2-step RACH, BWP switching,
carrier aggregation, NTN, SDAP multi-QFI and reflective QoS, and OFH/eCPRI interoperability.
