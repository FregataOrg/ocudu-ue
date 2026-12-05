from .common import I

I("PREP-01", "Define license and SPDX header policy for UE code", "docs build S", "",
  s="""Fix the licensing rules for all new UE files so that every later PR can be checked mechanically.""",
  ctx="""This repository is OCUDU upstream `dev` at `690d1c25` (see the baseline ADR, @PREP-03), licensed
`BSD-3-Clause-Open-MPI` and REUSE-compliant (`REUSE.toml`, `LICENSES/`, `.reuse/`). The UE uses the same license.
Upstream precedent for files created in 2026 (for example `include/ocudu/rrc/ue_cap_utils.h`): no Software Radio Systems
line; the header starts with `SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors`. Files that implement 3GPP
specifications add the 3GPP notice line; `.reuse/annotate-alt.txt` lists the paths that receive it.
Note: the `$COPYRIGHT$` / `$HEADER$` lines in `LICENSE` belong to the standard Open MPI license text.""",
  plan=[
      "Create `docs/ue/licensing.md` with the exact header for new files, following upstream: C++ files `// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors`, `// SPDX-License-Identifier: BSD-3-Clause-Open-MPI`, plus `// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.` for files that implement 3GPP specifications; CMake/YAML/Python with `#`; Markdown per `REUSE.toml`.",
      "State the rule for modifying existing upstream files: keep their header; add the OCUDU contributors line only when the file is substantially extended (upstream contributing guide).",
      "Add `include/ocudu/ue/`, `lib/ue/`, `lib/nas/`, `include/ocudu/nas/` to `.reuse/annotate-alt.txt` if that file drives the 3GPP notice, so `reuse annotate` produces the right header.",
      "Add the contributing organisation to `CONTRIBUTORS.md` as the upstream contributing guide requires (confirm the name with the maintainer in the PR).",
      "Document which third-party licenses are acceptable for linking (permissive only) and that AGPL/GPL source must never be copied (details in @PREP-02).",
      "Add a `reuse lint` step description to be wired into CI by @PREP-08.",
  ],
  acc=[
      "`docs/ue/licensing.md` exists and shows a copy-pasteable header for each file type.",
      "`reuse lint` passes locally on the repository.",
      "`CONTRIBUTORS.md` updated after the maintainer confirmed the organisation name.",
  ])

I("PREP-02", "Write clean-room policy for AGPL reference implementations and update CONTRIBUTING.md", "docs S ueransim srsue open5gs", "PREP-01",
  s="""Define how contributors (human or AI agent) may consult UERANSIM, srsRAN 4G and Open5GS without contaminating the BSD code base.""",
  ctx="""UERANSIM, srsRAN 4G (srsUE) and Open5GS are AGPL-3.0. The project owner wants new components to be written after
checking how other projects interpret the specifications, but no AGPL code may be copied. AI agents that read AGPL
source right before writing code are a specific risk, so the rules must be explicit and checkable.""",
  plan=[
      "Create `docs/ue/clean-room.md` with these rules: (1) the 3GPP specification is the source of truth; (2) AGPL projects may be read only to resolve how a clause is interpreted; (3) never copy or translate code, comments, identifiers, table layouts or file structure; (4) write down the behaviour in your own words as 'spec interpretation notes' before coding; (5) never paste AGPL code into issues, PRs, commits or prompts stored in the repo; (6) in-tree OCUDU code (same license) may be reused freely; (7) permissive projects (e.g. free5GC, Apache-2.0) may be consulted, copying requires attribution and maintainer approval.",
      "Define the mandatory PR section `References consulted` (list of external files read, or `none`) and `Spec interpretation notes`.",
      "Define the reviewer checklist item: reviewer compares suspicious passages against the listed references.",
      "State that AGPL binaries (srsUE, Open5GS) may be executed as external processes for testing but are never vendored into this repository.",
      "Extend `CONTRIBUTING.md` with a 'UE development' section linking to `docs/ue/licensing.md` and `docs/ue/clean-room.md`.",
  ],
  acc=[
      "`docs/ue/clean-room.md` exists and is linked from `CONTRIBUTING.md`.",
      "The PR template created in @PREP-17 can reference the two mandatory sections by name.",
  ])

I("PREP-03", "ADR: OCUDU baseline commit and upstream synchronisation policy", "docs build S", "",
  s="""Record the decided OCUDU baseline and the policy for bringing in upstream changes.""",
  ctx="""Decisions taken by the maintainer (2026-12-02):
- Baseline: the current `main`, upstream `dev` at `690d1c25` (2026-11-06). It is 939 commits after the 26.10 release tag
  `release_26_10` (`e0db566a`, 2026-09-30); roughly 2000 files differ in substance, including the PHY dummy FAPI adaptor
  (`lib/fapi_adaptor/phy_dummy/`, added 2026-10-16) that the virtual L1 builds on. The release tag was therefore not used.
- Upstream source for automation: the GitHub mirror `https://github.com/ocudu/ocudu` (GitLab is not reachable from the agent
  environment). Upstream branches: `dev` (development), `main`; release tags `release_YY_MM`.
- Tracking: daily monitoring of upstream `dev` and the impact assessment on open issues run outside this repository
  (external automation), to keep the repository free of tooling that is not directly related to the UE. The UE quality
  workflow (`.github/workflows/ue_quality.yml`) exposes `workflow_dispatch` so that external automation can start the
  full build and test run.""",
  plan=[
      "Write `docs/ue/adr/0001-ocudu-baseline.md` recording: the baseline commit and why the 26.10 tag was not used; the upstream remote URLs (GitLab primary, GitHub mirror for automation); the tracking mechanism.",
      "Sync method: upstream changes enter only through a PR named `upstream: merge ocudu dev <short-sha>` that merges an upstream `dev` commit with a merge commit; UE CI must pass; conflicts resolved in that PR. Trigger: when the impact assessment flags a needed change, and at least once per upstream release tag (next: 27.04).",
      "Modification rule: UE work does not change files outside UE paths unless the issue says so; unavoidable changes to OCUDU code go in separate commits labelled `type:upstream` so they can be proposed upstream (upstream requires an issue or an OCUDU Improvement Proposal for larger changes).",
      "Keep `.gitlab*` files untouched for clean merges.",
      "Record the version facts used by other issues: `CHANGELOG`/`version.cmake` still say 26.10 on this baseline; RRC ASN.1 is generated from TS 38.331 v18.8.0.",
  ],
  acc=["ADR merged and linked from `docs/ue/README.md`."])

I("PREP-04", "ADR: repository layout, namespaces and target naming for UE code", "docs build S", "",
  s="""Record the decided layout so that every later issue can name exact paths, following OCUDU precedent.""",
  ctx="""Decisions taken by the maintainer (2026-12-02), based on a survey of the tree and of the upstream developer guide:
- Upstream precedent: one product = `include/ocudu/<product>/` + `lib/<product>/` mirrored 1:1 (cu_cp, cu_up, du), with a
  product namespace equal to the binary name (`ocucp`, `ocuup`, `odu`; apparently derived from srsRAN's `srs_cu_cp`,
  `srs_cu_up`, `srs_du`). Reused layers (phy, mac, rlc, pdcp, ...) stay in namespace `ocudu`. A top-level
  `include/<other>/` has no precedent.
- `ocudu::ue` cannot be used: `class ocudu::ue` exists in `lib/scheduler/ue_context/ue.h`. Many `ue_`/`rrc_ue` names exist
  on the gNB side (`lib/rrc/ue/` is the CU-CP per-UE RRC; CMake targets `du_ue`, `ue_sched`,
  `ocudu_ue_location_manager`, `ocudu_ue_security_manager`).""",
  plan=[
      "Write `docs/ue/adr/0002-repo-layout.md` with the decided layout: public headers `include/ocudu/ue/<area>/`; sources and private headers `lib/ue/<area>/`; NAS 5GS codec as its own protocol area `include/ocudu/nas/` + `lib/nas/` (namespace `ocudu::nas`, target `ocudu_nas`) because the UE and test peers (fake AMF) share it; application `apps/ue/` producing binary `oue`; unit tests `tests/unittests/ue/<area>/`; integration tests `tests/integrationtests/ue/`; test doubles `tests/test_doubles/ue/`; fuzzers `tests/fuzz/ue/<area>/`; documentation `docs/ue/`.",
      "Areas under `ue/`: `l1_l2`, `virtual_l1`, `phy`, `mac`, `rlc`, `pdcp`, `sdap`, `rrc`, `nas`, `security`, `usim`, `gw`, `stack`, `support`.",
      "Namespace: `ocudu::oue` for all UE-specific code (product namespace, same as the binary name `oue`). Document the block style used by the surrounding upstream code (`namespace ocudu { namespace oue {` and `namespace ocudu::oue {` both exist upstream; pick one for UE code and state it).",
      "CMake targets: `ocudu_ue_<area>` (upstream rule `ocudu_<area>[_<sub>]`). Rule: a UE target name must not be a prefix of, or differ only by a suffix from, an existing target (for example use `ocudu_ue_kdf`, not `ocudu_ue_security`, next to `ocudu_ue_security_manager`). Test labels: `ue_<area>` per directory.",
      "Naming rule for UE classes: prefix UE-side entities with `ue_` only where the gNB side has no same-named concept; never reuse gNB names such as `rrc_ue`, `ue_manager`, `ue_context`, `du_ue` (use for example `ue_rrc_entity`, `ue_nas_5gmm`).",
      "Upstream conventions that apply unchanged: snake_case files, `#pragma once`, interfaces in `include/`, `*_impl` and private headers in `lib/`, factories `*_factory.h`/`*_factories.h`, comment rules in `docs/agents/code_comments.md`, layer rules of the upstream developer guide (decide the layer before writing code).",
      "Tests are grouped by layer, never by phase.",
      "Add a one-page `docs/ue/README.md` index linking ADRs, licensing, clean-room policy and the roadmap (milestones and deferred topics: GPU/FPGA offload, 2-step RACH, BWP switching, CA, NTN, SDAP multi-QFI, OFH/eCPRI interop).",
  ],
  acc=[
      "ADR merged; `docs/ue/README.md` lists the layout and the deferred topics.",
      "Open issues that mention paths, namespaces or targets are consistent with the ADR (already updated on 2026-12-02; re-check and comment on any remaining mismatch).",
  ])

I("PREP-05", "Add UE CMake skeleton (libraries, app stub, build option)", "infra build M", "PREP-03 PREP-04",
  s="""Create the empty UE build targets inside the existing OCUDU CMake tree so that later issues only add sources.""",
  plan=[
      "Add `option(ENABLE_UE \"Build the OCUDU UE\" ON)` to the top-level `CMakeLists.txt` and guard all UE directories with it.",
      "Create `lib/ue/CMakeLists.txt` and hook it from `lib/CMakeLists.txt`. Add a first library `ocudu_ue_support` (`lib/ue/support/ue_version.cpp`, header `include/ocudu/ue/support/ue_version.h`) that links `ocudu_support` and `ocudulog` only.",
      "Create `apps/ue/CMakeLists.txt` with executable `oue` (`apps/ue/ue.cpp`) that prints the version and exits; hook it from `apps/CMakeLists.txt`.",
      "Create `tests/unittests/ue/CMakeLists.txt` hooked from `tests/unittests/CMakeLists.txt` with one smoke test `ue_version_test` (labels `ue`).",
      "Verify that configuring with `-DENABLE_UE=ON` and optional backends disabled (`-DENABLE_UHD=OFF -DENABLE_ZEROMQ=OFF -DENABLE_CUDA=OFF -DENABLE_DPDK=OFF -DENABLE_LIBNUMA=OFF`) builds the UE targets.",
      "Add a convenience target `ue_all` that depends on every UE library, app and test so CI can build only UE code.",
  ],
  reuse=["`ocudu_support`, `ocudulog` targets", "CMake patterns in `tests/unittests/pdcp/CMakeLists.txt`"],
  acc=[
      "`cmake --build build --target ue_all` succeeds with gcc and clang.",
      "`ctest --test-dir build -L ue` runs `ue_version_test` and passes.",
      "`-DENABLE_UE=OFF` leaves the OCUDU build unchanged.",
  ])

I("PREP-06", "UE test integration: CTest labels and requirement tagging", "infra test build S", "PREP-05",
  s="""Define and implement the CTest label scheme and requirement IDs used by all UE tests.""",
  plan=[
      "Document in `docs/ue/testing.md` the labels: every UE test gets `ue` plus one of `ue_loopback`, `ue_pdcp`, `ue_rlc`, `ue_mac`, `ue_rrc`, `ue_nas`, `ue_sec`, `ue_vl1`, `ue_app`, `ue_phy_split72`, `ue_phy_split8`, `ue_e2e_vl1`; add `tsan` where the test exercises more than one executor and `ue_rtsan` for real-time path tests.",
      "Provide a CMake helper `ue_add_gtest(<name> LABELS <...> LIBS <...> SOURCES <...>)` in `tests/unittests/ue/CMakeLists.txt` that calls `add_executable`, links `GTest::gtest` and `ocudu_gtest_main`, adds `${CMAKE_SOURCE_DIR}` to the include path and calls `gtest_discover_tests` with the labels.",
      "Requirement tagging: each test tags the issue it verifies with `OCUDU_TEST_REQUIREMENTS(\"UE-<ISSUE-ID>\")` from `tests/ocudu_test_requirements.h` (example `UE-P0-06`). Document this rule.",
      "Document the test pyramid names to avoid confusion with PHY 'L1': `unit`, `pairwise`, `e2e-vl1`, `phy-vector`, `e2e-zmq`, `rf`.",
      "Convert `ue_version_test` to the helper as the reference example.",
  ],
  reuse=["`tests/ocudu_test_requirements.h`", "`tests/test_doubles/utils` (`ocudu_gtest_main`, `test_rng`)", "`cmake/modules/gtest_requirements.cmake`"],
  acc=[
      "`ctest --test-dir build -L ue -N` lists the smoke test with its labels.",
      "`docs/ue/testing.md` documents labels, helper and requirement tag rule.",
  ])

I("PREP-07", "CMake presets for UE sanitizer, RTSan, fuzz and coverage builds", "infra build S", "PREP-05",
  s="""Provide named build configurations so that agents and CI use identical flags.""",
  ctx="""OCUDU already defines `ENABLE_ASAN`, `ENABLE_UBSAN`, `ENABLE_TSAN`, `ENABLE_RTSAN`, `ENABLE_GCOV` and `ENABLE_FUZZTESTS`
in the top-level `CMakeLists.txt`. ASan and TSan cannot be combined. RTSan needs a recent Clang.""",
  plan=[
      "Add `CMakePresets.json` (or `cmake/ue_presets/` if the maintainer prefers) with presets: `ue-asan` (Debug, ASAN+UBSAN, default for development), `ue-tsan`, `ue-rtsan` (clang only), `ue-fuzz` (clang, `ENABLE_FUZZTESTS`), `ue-gcov`, `ue-release`.",
      "All presets set `ENABLE_UE=ON`, `BUILD_TESTING=ON`, Ninja generator, and turn off radio/accelerator backends that are not needed for unit tests.",
      "Document minimum compiler versions actually required for each preset (determine the Clang version that accepts `-fsanitize=realtime`).",
      "Document in `docs/ue/testing.md` the standard commands: `cmake --preset ue-asan && cmake --build --preset ue-asan --target ue_all && ctest --preset ue-asan -L ue`.",
  ],
  acc=[
      "Each preset configures and builds `ue_all` on Ubuntu 24.04 (RTSan/fuzz presets with clang).",
      "The smoke test passes under `ue-asan` and `ue-tsan`.",
  ])

I("PREP-08", "GitHub Actions: UE pull-request workflow", "infra ci M", "PREP-06 PREP-07",
  s="""Run the fast UE checks on every PR: build with gcc and clang, ASan+UBSan unit tests, license lint.""",
  ctx="""Decision: CI runs on GitHub Actions. PR checks must be deterministic and fast (in-process tests only; the fake AMF
E2E gate is added later by @P1B-20). The nightly workflow is @PREP-09.""",
  plan=[
      "Create `.github/workflows/ue_pr.yml` triggered on `pull_request` and on pushes to `main`.",
      "Job matrix: `ubuntu-24.04` x {gcc, clang}. Steps: checkout; install dependencies with `docker/scripts/install_dependencies.sh`; `sudo sysctl -w vm.mmap_rnd_bits=28` (required for ASan on Ubuntu 24.04); configure preset `ue-asan`; build target `ue_all`; `ctest -L ue --output-on-failure -j$(nproc)`; upload JUnit XML.",
      "Add job `lint`: `reuse lint`, and `clang-format --dry-run --Werror` on changed UE files.",
      "Use `ccache` (actions cache) to keep the PR run short; record the wall time in the PR description.",
      "Mark the jobs as required status checks (document the branch-protection setting for the maintainer; do not change repository settings from the workflow).",
  ],
  acc=[
      "A PR that breaks a UE test fails the workflow; a clean PR passes on both compilers.",
      "The workflow file passes `actionlint`.",
  ])

I("PREP-09", "GitHub Actions: nightly cron workflow skeleton", "infra ci M", "PREP-08",
  s="""Create the scheduled workflow that will host slow checks: TSan, coverage, long fuzzing and the Open5GS end-to-end run.""",
  plan=[
      "Create `.github/workflows/ue_nightly.yml` with `schedule` (cron, once per day) and `workflow_dispatch`.",
      "Jobs now: `tsan` (preset `ue-tsan`, `ctest -L ue`), `coverage` (preset `ue-gcov`, gcovr HTML + summary artifact).",
      "Placeholder jobs (disabled with `if: false` and a comment naming the enabling issue): `fuzz-long` (@P1A-27, @P1A-28, @P1B-14), `e2e-open5gs` (@P1B-23), `stress-loopback` (@P0-13), `e2e-zmq` (@P2B-12).",
      "On failure, the workflow opens or updates a single issue titled `Nightly failure` with the failing job names (use `gh issue` with the workflow token).",
  ],
  acc=[
      "Manual dispatch runs `tsan` and `coverage` successfully and uploads the coverage artifact.",
      "Placeholders are present and reference their enabling issues.",
  ])

I("PREP-10", "CI guards: reject empty tests and sleep-based waits", "infra ci test S", "PREP-08",
  s="""Add mechanical checks that keep the test suite honest and deterministic.""",
  ctx="""The harness skeleton in the planning documents contains tests whose body is only `SUCCEED()`. Such tests must never
reach `main`. The test strategy also forbids real-time waits in tests.""",
  plan=[
      "Add `scripts/ue/check_tests.py` that scans `tests/**/ue/**` and fails on: a `TEST*` body without any `ASSERT_`/`EXPECT_` (or helper call listed in an allow-list file); `SUCCEED()` as the only statement; `std::this_thread::sleep_for`, `sleep(`, `usleep(` (allow-list file for justified exceptions such as real-time E2E tests).",
      "Run the script in the `lint` job of `ue_pr.yml`.",
      "Add unit tests for the script itself (`scripts/ue/tests/`) with positive and negative samples.",
  ],
  acc=[
      "A PR adding `TEST(X, Y) { SUCCEED(); }` under `tests/unittests/ue/` fails CI.",
      "A PR adding `sleep_for` in a UE unit test fails CI.",
  ])

I("PREP-11", "Deterministic UE test fixture base (manual workers, virtual time, seeded RNG)", "test infra S", "PREP-06",
  s="""Provide the shared gtest fixture that all UE protocol tests derive from, so that time and task execution are fully controlled.""",
  plan=[
      "Create `tests/test_doubles/ue/ue_test_fixture.h` with class `ue_deterministic_test : public ::testing::Test` owning a `timer_manager`, named `manual_task_worker` instances (at least `rt_worker` and `ctrl_worker`), and `timer_factory` members (not locals).",
      "Provide `advance_ms(unsigned)` (per ms: `timers.tick()` then drain all workers until no task is pending) and `run_pending()`.",
      "Initialise the byte buffer pool once per process if required (`init_byte_buffer_segment_pool`) and set up `ocudulog` to a test sink; flush logs on failure.",
      "Seed handling: use `tests/test_doubles/utils/test_rng.h`; print the seed on failure so the run can be reproduced.",
      "Add `ue_test_fixture_test.cpp`: a timer set to 50 ms fires exactly after `advance_ms(50)`; a task deferred between two workers runs in order.",
  ],
  reuse=["`include/ocudu/support/executors/manual_task_worker.h`", "`include/ocudu/support/timers.h`", "`tests/test_doubles/utils/test_rng.h`", "`tests/unittests/support/task_executor_test_doubles.h`"],
  acc=["`ctest -L ue` passes the fixture self-tests under `ue-asan` and `ue-tsan`.", "No real-time waits are used."])

I("PREP-12", "Re-audit: how PHY tests and test vectors work in this tree", "research phy S", "",
  s="""Establish which PHY test assets actually exist in this repository and how UE PHY tests can obtain reference data.""",
  ctx="""The raw test audit (section 2.5) picked up unrelated files, so PHY test vectors were never audited. A quick check of
this tree shows no `*_test_data.h`, no `.tar.gz` vector archives and no `*_vectortest.cpp` under `tests/unittests/phy`;
PHY tests here are unit tests with spies/doubles plus `pxsch_bler_test` and `pxsch_chain_test`. This must be confirmed
before Phase 2a planning relies on vectors.""",
  plan=[
      "Inventory `tests/unittests/phy/**`, `tests/integrationtests/phy/**`, `tests/benchmarks/phy/**`: per directory list the test style (unit with doubles, chain/loopback, BLER, benchmark) and the data source (`TEST_DATA_DIR` usage, generated on the fly, files).",
      "Check upstream OCUDU (`dev`) and its documentation for separately distributed vector packages; record how they are fetched and their license.",
      "For each UE receiver (PBCH, PDCCH, PDSCH) and transmitter (PUSCH, PUCCH, PRACH) name the in-tree gNB processor that can produce or consume its reference signal (for example `ssb_processor`, `pdcch_processor`, `pdsch_processor`, `pusch_processor`, `pucch_processor`, `prach_detector`, `prach_generator`).",
      "Write `docs/ue/audit/phy-test-assets.md` and update the bodies of @P2A-04, @P2A-05 and @P2A-06 if their assumptions change.",
  ],
  acc=["Report merged; the three Phase 2a issues are confirmed or amended with a comment linking the report."])

I("PREP-13", "Re-audit: ZMQ radio, gNB test mode, benchmarks, fuzz harness, Open5GS container", "research rf ci S", "",
  s="""Fill the gaps of the first test audit for assets needed from Phase 1b onwards.""",
  plan=[
      "ZMQ: document `lib/radio/zmq` configuration (ports, sample-rate constraints, TX/RX timing behaviour) and how the gNB app is configured for it; note what a UE-side radio session needs.",
      "gNB test mode and dummy PHY: document `lib/du/du_high/test_mode/`, `configs/testmode.yml` and `lib/fapi_adaptor/phy_dummy/` (how the gNB runs without a PHY, clock modes).",
      "Fuzzing: summarise `tests/fuzz/README.md`, `run_fuzzers.sh`, `gen_corpus.py`, `seeds.py` conventions and the Dockerfile so UE fuzzers follow them.",
      "Open5GS: document `docker/open5gs/` (compose files, `subscriber_db.csv.example`, `add_users.py`, `setup_tun.py`) and what is needed to register a test subscriber.",
      "Benchmarks: list `tests/benchmarks/**` entries relevant to UE reuse (PDCP, RLC, PHY).",
      "Write `docs/ue/audit/runtime-test-assets.md`.",
  ],
  acc=["Report merged and linked from `docs/ue/README.md`."])

I("PREP-14", "Re-audit: MAC, scheduler, RRC, NGAP, CU-CP/CU-UP test doubles; path map between baseline and audited commit", "research mac rrc S", "",
  s="""Complete the code audit for areas the first pass skipped and produce the path map needed to read the planning documents against this tree.""",
  ctx="""The first audit truncated several lists (exactly 60 or 30 entries) and did not cover MAC, scheduler, RRC, NGAP, gateways,
ROHC or any tests. Several in-tree assets are directly useful as UE counterparts or test peers.""",
  plan=[
      "For each of `lib/mac`, `lib/scheduler/support`, `lib/rrc/ue`, `lib/ngap`, `lib/gtpu`, `lib/rohc`, `lib/ran`, `include/ocudu/ran/**`: list files reusable by the UE as-is (for example `include/ocudu/ran/pdcch/dci_packing.h`, `pdcch_candidates.h`, `sch/tbs_calculator.h`, `prach/*`, `logical_channel/*`) and files useful as the mirror implementation of a UE function (for example `lib/mac/mac_dl/dl_sch_pdu_assembler.cpp` vs UE DL demux, `lib/mac/mac_ul/mac_ul_sch_pdu.cpp` vs UE UL mux, `lib/mac/mac_dl/rar_pdu_assembler.cpp`).",
      "List test peers: `tests/unittests/cu_cp/test_doubles/mock_amf.*`, `mock_du.*`, `mock_cu_up.*`, `mock_xnc_cu_cp.*`, `tests/integrationtests/du_high/test_utils/du_high_env_simulator.*`, `du_high_ue_simulator.*`, `tests/integrationtests/du_high_cu/du_high_cu_test_simulator.*`; describe what each provides.",
      "Produce a table 'path in planning documents' -> 'path in this repository' for every path cited in the Implementation Plan, Module Audit, Test Strategy, Test Asset Catalog and both skeleton documents; mark missing ones.",
      "Report lines of code per reusable library (use `cloc` or `wc -l`).",
      "Write `docs/ue/audit/code-reaudit.md`.",
  ],
  acc=["Report merged; path map covers all cited paths; findings that change other issues are posted as comments on them."])

I("PREP-15", "Verify licenses of reference projects and runtime dependencies", "research docs S ueransim srsue open5gs", "PREP-01",
  s="""Confirm from primary sources the license of every external project we read, link or execute.""",
  plan=[
      "Check the LICENSE file at the audited commits: UERANSIM `4f45e18f` (planning documents say AGPL-3.0; older upstream versions were GPL-3.0), srsRAN 4G `cc8f48a7`, Open5GS v2.8.0, free5GC (expected Apache-2.0).",
      "Check link-time dependencies of UE targets: UHD, libzmq, mbedTLS/OpenSSL, intel-ipsec-mb, yaml-cpp, fmt, FFTW, GoogleTest; record license and whether linking is static or dynamic.",
      "State the consequence for binary distribution of `oue` when built with `ENABLE_UHD=ON` (UHD is GPL-licensed unless a commercial license is used); recommend default build options for released binaries.",
      "Write `docs/ue/third-party.md` with a table (project, version/commit, license, how used: read-only reference / linked / executed externally).",
  ],
  acc=["`docs/ue/third-party.md` merged; every entry cites the file or URL the license was read from."])

I("PREP-16", "Specification baseline: freeze versions and record them in the repository", "docs research S", "",
  s="""Pin one version of every specification the issues cite and record it in the repository, so that clause numbers in issues and code comments are unambiguous.""",
  ctx="""Status on 2026-12-02: the maintainer's spec index `UE_Specs_Master_Index_v5.xlsx` (Google Drive, folder
`OCUDU_OSS_UE_Specs`, PDFs in `01_3GPP`) now holds 55 documents, including all core specs (38.211-38.215, 38.300,
38.304, 38.321-38.323, 37.324, 38.331, 24.501, 24.007, 23.003, 23.122, 23.501, 23.502, 33.501, 33.102, 33.220,
35.206-35.208, 31.101, 31.102, ETSI TS 102 221, 38.413, 38.415, 38.401, 38.423, 29.281, 38.101-1, 38.101-4, 38.133,
TR 38.901, 38.508-2, 38.523-2). Its `Version_Survey` sheet shows that for every new spec the latest Rel-18 version on the
3GPP archive equals the latest on ETSI (as of 2026-10). TS 38.331 is pinned to v18.8.0 because `lib/asn1/rrc_nr` is
generated from it (`include/ocudu/asn1/rrc_nr/rrc_nr.h`: "3GPP TS ASN1 RRC NR v18.8.0 (2025-12)").
All clause citations in the open issues were checked against these documents on 2026-12-02 and corrected.""",
  plan=[
      "Write `docs/ue/spec-baseline.md`: freeze rule (latest Rel-18 version published by ETSI as of 2026-10, except TS 38.331 = v18.8.0 to match the ASN.1 code); table with spec number, title, pinned version, ETSI date, layer, GitHub label `spec:<n>`. Take versions from the `Version_Survey` sheet and the cover pages; do not invent versions.",
      "Record the known consequence of the 38.331 exception: RRC is from 2025-12 while the other core specs are from 2026-09; when an IE or procedure differs, TS 38.331 v18.8.0 wins for anything encoded on the air interface.",
      "Re-survey the first nine documents (3G-01..3G-09: 38.508-1, 38.509, 38.523-1/-3, 38.521-1, 38.521-4, 38.533, 27.007, 38.306), which were collected before the version survey; in particular check the claim in the index that 38.521-4 v18.11.0 is a Rel-19 reference version.",
      "List documents still missing and who obtains them: TS 36.509 (test-control message contents referenced by TS 38.509, needed by #144); TS 38.523-2 and TS 38.508-2 Release 19 (the Rel-18 versions are pointer versions, needed by #146); GSMA TS.11 Annex E (coverage loss case, #151); Microsoft MBIM extensions (only if #148 selects MBIM). TS 38.104 is not needed (TS 38.101-1 covers the UE synchronisation raster).",
      "Note reading limits for agents: Google Drive text extraction truncates large PDFs (38.133, 38.331, 24.501, 23.502, 38.523-1, 38.533) after the table of contents; agents that need clause bodies must open the PDF itself.",
      "Add the `spec:*` labels used by issues to the table and remove any label that has no pinned document.",
  ],
  acc=["`docs/ue/spec-baseline.md` merged; every `spec:*` label used by open issues appears in the table with a pinned version.", "Missing-document list agreed with the maintainer."])

I("PREP-17", "Issue and pull-request templates for the agent workflow", "infra docs S", "PREP-02",
  s="""Encode the working agreement (issue with an implementation plan -> agent implements -> tests pass -> PR -> human review -> merge commit) in templates.""",
  plan=[
      "Add `.github/ISSUE_TEMPLATE/ue_task.yml` with the sections used by the planned issues: Summary, Context, Scope, Implementation plan, Spec references, Reference implementations (read-only), Acceptance criteria, Dependencies, Definition of Done.",
      "Add `.github/ISSUE_TEMPLATE/ue_design.yml` for `needs-design` issues (problem, options, recommendation, decision).",
      "Add `.github/PULL_REQUEST_TEMPLATE.md` with: `Closes #`, summary of changes, test evidence (commands and result), `Spec clauses implemented`, `Spec interpretation notes`, `References consulted` (mandatory, `none` allowed), checklist (SPDX headers, clang-format, no sleep in tests, no changes outside UE paths or justified).",
      "Document the branch naming rule `ue/<issue-id-lowercase>-<short-slug>` and that PRs are merged with a merge commit.",
      "Commit subject rule (upstream style): `component: brief change description`, at most 50 characters, all lowercase, no trailing period; components for this project are `ue_<area>` (e.g. `ue_mac: add contention-based ra`), `nas`, `ci`, `docs`, `upstream`; several components as `ue_mac, ue_rrc: ...`.",
      "Decide and document whether this repository requires a DCO sign-off (upstream requires `Signed-off-by` and an `Assisted-by:` trailer for AI-assisted commits; AI agents cannot sign off).",
  ],
  acc=["Creating a new issue and a new PR in the GitHub UI shows the templates."])

I("PREP-18", "Extend AGENTS.md with the UE development guide", "docs S", "PREP-04 PREP-06",
  s="""Give AI agents one authoritative page describing how to consume a UE issue.""",
  ctx="""`AGENTS.md` and `CLAUDE.md` already exist with OCUDU C++ guidelines (`docs/agents/code_comments.md`, chrono types for
time configuration). Agents implementing UE issues are lightweight models, so the guide must be short and explicit.""",
  plan=[
      "Add `docs/agents/ue_development.md` and link it from `AGENTS.md`.",
      "Content: (0) commit subject rule and trailers from @PREP-17; (1) workflow: check that all 'Blocked by' issues are closed, create the branch, implement only the scope, run the acceptance commands, open the PR with the template; (2) layout and naming from @PREP-04; (3) build/test commands from @PREP-07; (4) test rules: deterministic fixture from @PREP-11, labels and requirement tags from @PREP-06, no `sleep`, no empty tests; (5) real-time rules: no allocation, locks or logging with allocation on the slot path; (6) reuse rule: prefer in-tree OCUDU types and helpers, never duplicate them; (7) clean-room rule summary with link to `docs/ue/clean-room.md`; (8) when to stop and ask: spec ambiguity, need to change files outside UE paths, missing dependency, acceptance criteria that cannot be met.",
      "List topics that are out of scope until the maintainer opens issues for them: GPU/FPGA offload, 2-step RACH, BWP switching, carrier aggregation, NTN, SDAP multi-QFI, OFH/eCPRI interop.",
  ],
  acc=["`AGENTS.md` links the guide; the guide fits in roughly two screens and contains the eight items."])

I("PREP-19", "Developer environment: container and baseline gNB + Open5GS run", "infra docs M open5gs", "PREP-03",
  s="""Document and script a reproducible environment in which the OCUDU gNB and Open5GS run, as the peer for later UE tests.""",
  plan=[
      "Write `docs/ue/dev-environment.md`: supported OS (Ubuntu 22.04/24.04), dependency installation via `docker/scripts/install_dependencies.sh`, build commands for `gnb` and UE presets.",
      "Describe how to start Open5GS with `docker/open5gs/` (compose file, env file) and how to add the test subscriber (IMSI, K, OPc, APN/DNN) used by all UE tests; put the values in `docs/ue/test-subscriber.md`.",
      "Describe how to run the gNB against Open5GS with ZMQ radio and confirm NG setup succeeds (AMF log shows the gNB connected).",
      "Add `docker/ue/Dockerfile` (development image with gcc, clang, ninja, ccache and the dependencies) and a `docker/ue/README.md`.",
      "Optional: note how to run srsUE (AGPL, external binary, never vendored) against the gNB as a behavioural baseline.",
  ],
  acc=[
      "Following the document on a clean machine results in gNB connected to Open5GS (NG Setup complete).",
      "The development image builds `ue_all` and runs `ctest -L ue`.",
  ])

I("PREP-20", "Review inherited CI and repository metadata (ccpp.yml, docker.yml, .gitlab, README)", "infra ci docs S", "PREP-08",
  s="""Decide what happens to the CI configuration and top-level documentation inherited from OCUDU so that they do not conflict with UE workflows.""",
  ctx="""`.github/workflows/ccpp.yml` builds and tests the whole OCUDU tree on every push (and expects `secrets.CI_TOKEN` and
submodules); `.github/workflows/docker.yml`, `.gitlab-ci.yml` and `.gitlab/` come from upstream. The README describes the
CU/DU project only.""",
  plan=[
      "For `ccpp.yml` and `docker.yml`: choose keep / restrict to manual dispatch and nightly / remove, and apply. Recommended: keep the full OCUDU build as a nightly and manual job so regressions in shared code are still caught, but do not run it on every push.",
      "Keep `.gitlab*` files untouched (needed for clean upstream merges) and state this in `docs/ue/adr/0001-ocudu-baseline.md`.",
      "Add a short 'OCUDU UE' section at the top of `README.md` (what this repository is, status, link to `docs/ue/README.md`) without rewriting the upstream text.",
      "List other inherited automation that may fire unexpectedly (`.coderabbit.yaml`, `.githooks`, `.oss-scanner`) and state whether each is used.",
  ],
  acc=["Pushing a UE-only change triggers only the UE workflows; README links to the UE documentation."])
