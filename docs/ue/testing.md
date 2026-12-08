# Testing the UE

## Test levels

The UE has its own physical layer, so "L1" is ambiguous in test names. The test levels have these names:

| Level        | What runs                                                                               | Area labels                         |
| ------------ | --------------------------------------------------------------------------------------- | ----------------------------------- |
| `unit`       | One UE component with test doubles                                                      | Layer labels (`ue_mac`, `ue_rrc` …) |
| `pairwise`   | A UE layer against the matching gNB layer of OCUDU, in one process (reverse loopback)   | `ue_loopback`                       |
| `e2e-vl1`    | UE stack, gNB and core network (fake AMF in PR CI, Open5GS nightly) over the virtual L1 | `ue_e2e_vl1`                        |
| `phy-vector` | UE PHY processors against gNB processors or independently generated vectors             | `ue_phy_split72`                    |
| `e2e-zmq`    | UE and gNB with the lower PHY and the ZeroMQ radio                                      | `ue_phy_split8`                     |
| `rf`         | Real radios in the lab; not run by CTest in CI                                          | none                                |

## Labels

Every UE test has the label `ue`, exactly one area label, and optionally extra labels.

| Area label       | Code under test                                                 |
| ---------------- | --------------------------------------------------------------- |
| `ue_support`     | `lib/ue/support`                                                |
| `ue_pdcp`        | `lib/ue/pdcp`                                                   |
| `ue_rlc`         | `lib/ue/rlc`                                                    |
| `ue_sdap`        | `lib/ue/sdap`                                                   |
| `ue_mac`         | `lib/ue/mac`                                                    |
| `ue_rrc`         | `lib/ue/rrc`                                                    |
| `ue_nas`         | `lib/nas` (NAS 5GS codec) and `lib/ue/nas`                      |
| `ue_sec`         | `lib/ue/security` (key derivation) and `lib/ue/usim`            |
| `ue_vl1`         | `lib/ue/l1_l2` (L1/L2 interface) and `lib/ue/virtual_l1`        |
| `ue_app`         | `lib/ue/gw`, `lib/ue/stack` and `apps/ue` (`oue`)               |
| `ue_loopback`    | `pairwise` tests                                                |
| `ue_e2e_vl1`     | `e2e-vl1` tests                                                 |
| `ue_phy_split72` | `lib/ue/phy`: upper PHY (Split 7.2x boundary)                   |
| `ue_phy_split8`  | `lib/ue/phy`: lower PHY and the ZeroMQ radio (Split 8 boundary) |

| Extra label | When                                                                                               |
| ----------- | -------------------------------------------------------------------------------------------------- |
| `tsan`      | Cross-executor work on real threads. The nightly `ue-tsan` preset runs all UE tests (`-L '^ue$'`). |
| `ue_rtsan`  | The test exercises a real-time path; RealtimeSanitizer jobs run `ctest -L rtsan`, which matches it |

The area labels and the extra labels are listed in `tests/unittests/ue/CMakeLists.txt` (`UE_TEST_AREA_LABELS`,
`UE_TEST_EXTRA_LABELS`). A new area label needs a change there and in this table.

`ctest -L` takes a regular expression, so anchor it:

```sh
ctest --test-dir build -L '^ue$'          # all UE tests
ctest --test-dir build -L '^ue_mac$'      # one area
ctest --test-dir build -L '^ue_(nas|rrc)$'
```

## Adding a test

Use `ue_add_gtest` in the `CMakeLists.txt` of the test directory (`tests/unittests/ue/<area>/`):

```cmake
ue_add_gtest(ue_version_test
             SOURCES ue_version_test.cpp
             LIBS ocudu_ue_support ocudu_versioning
             LABELS ue_support)
```

It creates the executable, links `GTest::gtest` and `ocudu_gtest_main` (which seeds `test_rng` and accepts
`--log_level=<level>`), adds `${CMAKE_SOURCE_DIR}` to the include path, registers the tests with `gtest_discover_tests`,
sets the labels and adds the executable to `ue_all`. Configuring fails if `LABELS` holds an unknown label or not exactly
one area label.

Put pairwise UE/gNB L2 loopback tests in [`tests/unittests/ue/loopback/`](../../tests/unittests/ue/loopback/) and label
them `ue_loopback`.

The labels are set through a separate CTest include file because the top-level wrapper of `gtest_discover_tests` cannot
pass a list of labels. The wrapper also forces `NO_PRETTY_VALUES` and discovery before the test run (`PRE_TEST`).

## Build presets

`CMakePresets.json` defines the build configurations that developers, agents and CI share. All presets build with Ninja
and `-march=x86-64-v3`, set `ENABLE_UE=ON` and `BUILD_TESTING=ON`, turn off the radio and accelerator backends that unit
tests do not need (UHD, Sidekiq, DIFI, DPDK, CUDA, MKL, ARMPL, FFTZ, TRX driver, plugins), and use the build directory
`build-<preset>/`, which git ignores.

| Preset       | Configuration                                    | Compiler                       | Tests run by `ctest --preset` |
| ------------ | ------------------------------------------------ | ------------------------------ | ----------------------------- |
| `ue-asan`    | Debug, ASan + UBSan; the default for development | default (`c++`), gcc or clang  | `-L '^ue$'`                   |
| `ue-tsan`    | Debug, TSan                                      | default (`c++`), gcc or clang  | `-L '^ue$'`                   |
| `ue-rtsan`   | Release with debug info, RTSan                   | `clang-20` (clang 20 or newer) | `-L '^ue_rtsan$'`             |
| `ue-fuzz`    | Debug, ASan + UBSan, libFuzzer harnesses         | `clang`                        | none (fuzzers are not tests)  |
| `ue-gcov`    | Debug, gcov instrumentation                      | `gcc`                          | `-L '^ue$'`                   |
| `ue-release` | Release                                          | default (`c++`)                | `-L '^ue$'`                   |

Standard commands:

```sh
cmake --preset ue-asan
cmake --build --preset ue-asan        # builds ue_all
ctest --preset ue-asan                # runs the tests labelled ue
```

The UE test presets fail if no tests match, with `ue-rtsan` allowing an empty selection. The slot clock tests have the
`ue_rtsan` label. Slot-path annotations are tracked in [#64].

[#64]: https://github.com/FregataOrg/ocudu-ue/issues/64

Use `CC=clang CXX=clang++ cmake --preset ue-asan` to build a default-compiler preset with clang. Set
`CMAKE_C_COMPILER_LAUNCHER=ccache` and `CMAKE_CXX_COMPILER_LAUNCHER=ccache` in the environment to use ccache. Local
overrides belong in `CMakeUserPresets.json`, which is not committed.

Toolchain requirements, checked on Ubuntu 24.04 with CMake 3.28, gcc 13.3, clang 18.1 and clang 20.1:

- CMake 3.25 or newer (preset schema version 6).
- ASan, TSan and libFuzzer with clang need the compiler runtime package (`libclang-rt-18-dev` for clang 18).
- RTSan needs clang 20 or newer (`clang-20 libclang-rt-20-dev`); clang 18 and 19 reject `-fsanitize=realtime`. The
  top-level `CMakeLists.txt` drops `ENABLE_RTSAN` silently when the compiler lacks it, so `lib/ue/CMakeLists.txt` stops
  the configuration instead.
- ASan and TSan cannot be combined; use separate presets.

## Requirement tags

Each test records the issue it verifies with `OCUDU_TEST_REQUIREMENTS` from `tests/ocudu_test_requirements.h`, as the
first statement of the test body. The identifier is `UE-` followed by the plan ID at the bottom of the issue (`PREP-05`,
`P0-06`, `P1A-24`):

```cpp
TEST(ue_version_test, app_name_is_ocudu_ue)
{
  OCUDU_TEST_REQUIREMENTS("UE-PREP-05");
  EXPECT_STREQ(oue::get_ue_app_name(), "OCUDU UE");
}
```

- When every test of a fixture verifies the same issue, put the tag in the fixture constructor or `SetUp()`.
- A test extended by a later issue keeps its tag and adds the new one:
  `OCUDU_TEST_REQUIREMENTS("UE-P0-06", "UE-P1A-24")`.
- The tag is a gtest test property: it appears in the gtest XML report only when the test runs. To collect the tags,
  configure with `-DOCUDU_TEST_REQUIREMENT_REPORTS=ON` (CMake 3.29 or newer) and see
  `cmake/modules/gtest_requirements.cmake`.

## Test rules

- Use real assertions such as `ASSERT_*` and `EXPECT_*`. `SUCCEED()` alone fails the
  [UE test checker](../../scripts/ue/check_tests.py). For a helper that contains assertions, prefer
  `ASSERT_NO_FATAL_FAILURE(helper(...))`. If the helper needs an exception, add `assertion NAME # reason` to the
  [allow-list](../../scripts/ue/check_tests_allowlist.txt) and explain what it asserts.
- Use [`ue_deterministic_test`](../../tests/test_doubles/ue/ue_test_fixture.h) for virtual time and manual workers.
  `advance_ms()` advances time in one-millisecond steps and drains queued work on each tick. Use `run_pending()` to
  drain work without advancing time. Override `on_tick()` to run code after the timer tick and initial worker drain.
- For a real-time test level such as `e2e-zmq` or `rf` that requires wall-clock time, add `sleep PATH # reason` to the
  allow-list and record the exception under **Deviations** in the pull request. Each exception applies to one exact
  repository-relative source path. See [CI](ci.md#ue-checks-on-pull-requests) for the checker scope and commands.
- Random inputs come from `test_rng`. `ocudu_gtest_main` seeds it, prints the seed when a test fails, and takes
  `--gtest_random_seed=<seed>` to reproduce a run.

### Real-thread tests

[ADR 0003](adr/0003-threading-model.md) requires real-thread tests for the UE executor handoffs, RLC RX with timer
expiry and stop, and PDCP crypto drain during DRB teardown and re-keying. Use the
[real-thread mapper](../../tests/test_doubles/ue/ue_thread_executor_mapper.h) and add the `tsan` label.

Synchronise on completion events such as futures without a timeout or worker joins. Avoid sleeps and bounded waits.
CTest's timeout is the watchdog. Assert invariants that hold for every legal interleaving. An assertion may rely on an
ordering only when a completion event or the executor contract establishes it. The real-thread mapper keeps FIFO order
within one lane, and lane priority orders only the tasks already queued when the strand takes its next task.
