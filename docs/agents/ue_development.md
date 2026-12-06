# OCUDU UE development guide

Use this guide when implementing an OCUDU UE GitHub issue. The issue defines the scope and acceptance criteria.

## Commits and DCO

Use a lowercase subject of at most 50 characters and add an `Assisted-by:` trailer.
Never add `Signed-off-by` or run `git commit -s`. The [UE workflow](../ue/workflow.md) is the source of truth.

## Issue to pull request

1. Check that every issue listed under **Blocked by** is closed before starting.
2. Branch from `main` using `ue/<plan-id-lowercase>-<short-slug>`.
3. Implement only the issue scope. Keep gNB code unchanged unless the issue calls for a change.
4. Run the issue's acceptance commands and record the results.
5. Open one PR for the issue using the [PR template](../../.github/PULL_REQUEST_TEMPLATE.md). Use `Closes #<issue-number>`
   and fill in verification, deviations, spec clauses, spec interpretation notes and references consulted.

If the issue calls for a change to a shared file outside UE paths, commit it separately. Apply `type:upstream` to the PR
and state whether the change is meant for upstream. Keep `.gitlab*` untouched. See [ADR 0001](../ue/adr/0001-ocudu-baseline.md)
and the [UE workflow](../ue/workflow.md).

## Layout and naming

| Content | Paths and names |
| ------- | --------------- |
| UE area | Public headers in `include/ocudu/ue/<area>`, sources and private headers in `lib/ue/<area>` |
| UE libraries | Namespace `ocudu::oue`, CMake target `ocudu_ue_<area>` |
| Shared NAS 5GS codec | `include/ocudu/nas`, `lib/nas`, namespace `ocudu::nas`, target `ocudu_nas` |
| UE application | `apps/ue`, binary `oue` |
| Tests and test doubles | `tests/*/ue`, grouped by layer |
| Docs, tooling and containers | `docs/ue`, `scripts/ue`, `docker/ue` |

The UE-side NAS state machines live in `lib/ue/nas`. See [ADR 0002](../ue/adr/0002-repo-layout.md).

## Build and verify

Run from the repository root. The default preset builds `ue_all` and runs tests labelled `ue`.

```sh
cmake --preset ue-asan
cmake --build --preset ue-asan
ctest --preset ue-asan
```

- Use `ue-tsan` for ThreadSanitizer or `ue-gcov` for GCC coverage in the same three commands.
- Use `ctest -L <label>` in the build directory to select tests by label. Anchor the regex, for example `ctest -L '^ue_mac$'`.
- Run `python3 scripts/ue/check_tests.py` from the repository root.
- Apply `clang-format` to changed C/C++ files. Run `reuse lint` for SPDX metadata.

See [presets](../../CMakePresets.json), [CI](../ue/ci.md), and the [development environment](../ue/dev-environment.md).

## Test rules

- Derive deterministic unit tests from [`ue_deterministic_test`](../../tests/test_doubles/ue/ue_test_fixture.h).
  Advance virtual time with `advance_ms()` and drain the manual workers with `run_pending()` as needed.
- Register tests with `ue_add_gtest`. Each test gets `ue`, exactly one area label, and any applicable extra labels.
- Tag each test with `OCUDU_TEST_REQUIREMENTS("UE-<plan ID>")` and cite the applicable 3GPP clause for protocol behaviour.
- Never use `sleep` calls except for documented host-level waits. Follow the allow-list and PR reporting rules for each
  exception. Write real assertions. Empty tests and `SUCCEED()`-only tests are forbidden.

See [UE testing](../ue/testing.md).

## Real-time path and reuse

- On the slot path and any other real-time path, never allocate on the heap, take a mutex or other lock, or log through
  a path that allocates. Preallocate outside the real-time path.
- Reuse in-tree OCUDU types, helpers and public headers. Never duplicate those implementations or include private
  `lib/` headers from UE targets.

## Clean-room and specification rules

- Treat any project without a confirmed compatible permissive license as restricted. This includes GPL, AGPL, LGPL,
  the OAI Public License and unlicensed code. Read restricted implementations only to resolve a specific clause.
- Never copy or translate restricted code, comments, identifiers, table layouts or file structure. Run restricted test
  binaries only as external processes. Never link or vendor them.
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
- You need to edit a file outside UE paths and the issue does not authorize it. See [ADR 0001](../ue/adr/0001-ocudu-baseline.md).
- A required dependency is missing or broken.
- You cannot meet an acceptance criterion.

## Deferred topics

Leave these out of scope until the maintainer opens issues for them. GPU/FPGA offload, 2-step RACH, BWP switching,
carrier aggregation, NTN, SDAP multi-QFI and reflective QoS, and OFH/eCPRI interoperability.
