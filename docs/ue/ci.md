# CI and inherited automation

## GitHub Actions workflows

| Workflow                              | Runs on                                 | Content                                                                                 |
| ------------------------------------- | --------------------------------------- | --------------------------------------------------------------------------------------- |
| `C/C++ CI` (`ccpp.yml`)               | Every push to any branch, manual        | Whole tree with GCC in Release, all unit tests. About 6 minutes with a warm ccache.     |
| `UE pull request` (`ue_pr.yml`)       | Pull requests, pushes to `main`, manual | `ue_all` and UE tests with GCC and Clang using `ue-asan`, plus UE lint.                 |
| `UE quality check` (`ue_quality.yml`) | Pull requests, pushes to `main`, manual | Reused-library tests (`REUSE_TEST_DIRS`) with Clang using `ue-asan`.                    |
| `UE nightly` (`ue_nightly.yml`)       | Manual or external `workflow_dispatch`  | UE tests with TSan, GCC coverage, and loopback stress.                                  |
| `Docker Builder` (`docker.yml`)       | Disabled in the repository settings     | Inherited from upstream. Would publish RAN images to the upstream Docker Hub namespace. |

A newer push to the same branch cancels a running `C/C++ CI` build, except on `main`. External automation starts
scheduled workflow runs through `workflow_dispatch` (ADR 0001).

The build workflows use a fixed ISA (`x86-64-v3`) and include it in their ccache keys. Hosted runners differ in CPU, and
objects built with `-march=native` on one runner can crash with SIGILL on another (#159, #160).

`ccpp.yml` and `docker.yml` are upstream files. `ccpp.yml` carries small fork-only changes (ccache, ISA, concurrency,
manual trigger); `docker.yml` is unchanged and disabled through the Actions settings instead, so that upstream merges do
not conflict. UE container images, when needed, get their own workflow.

### UE checks on pull requests

`UE pull request` uses the `ue-asan` configure, build and test presets for both compilers on Ubuntu 24.04. CTest selects
the `ue` label and uploads a JUnit report for each compiler. `UE quality check` uses the same configure and build
presets to build the Ninja targets for `REUSE_TEST_DIRS`, then runs CTest in each of those directories and uploads their
reports.

`UE lint` runs `reuse lint` on the whole checkout, runs the UE test checker and its Python unit tests, and runs
clang-format 21 on changed C/C++ files in the UE and shared NAS codec paths from ADR 0002. Formatting compares the PR
head with its merge base, uses the before and after commits for a push, and checks the selected commit against its first
parent for a manual run. Formatting passes when there are no matching files.

The [UE test checker](../../scripts/ue/check_tests.py) scans C/C++ sources in the four UE test roots from ADR 0002
(`tests/unittests/ue/`, `tests/integrationtests/ue/`, `tests/test_doubles/ue/`, and `tests/fuzz/ue/`). It checks
GoogleTest bodies for assertions and detects sleep-based waits anywhere in those sources, including in helpers and test
doubles. The checker joins continued lines, skips branches excluded by literal `#if` and `#elif` conditions of `0` or
`1`, and scans macro definitions without expanding them. See [Test rules](testing.md#test-rules) for allow-list policy.
Run both checks from the repository root.

```sh
python3 -B -m unittest discover -s scripts/ue/tests -v
python3 -B scripts/ue/check_tests.py
```

For local formatting, see the [clang-format 21 setup](../../.githooks/README.md#matching-the-ci-clang-format-version).
Run `reuse lint` from the repository root to check license metadata.

The `main` branch ruleset (28530866) currently requires no status checks. Reviewers verify the check results until the
maintainer enables required checks. Once the jobs have run, the maintainer can add these GitHub Actions checks under
**Require status checks to pass**.

- `UE tests (gcc)`
- `UE tests (clang)`
- `UE lint`

The ruleset matches exact check names. If a job rename or a matrix value change alters a required check name, update the
ruleset in the same change. Select the GitHub Actions app as the expected source for each required check.

The fast required set focuses on UE code. `Build on x86 (ubuntu-24.04, gcc)` builds and tests the whole tree in Release,
and `Reused libraries (clang-asan-ubsan)` runs the broader reused-library suite under sanitizers. Both jobs run longer
than the UE jobs. Reviewers check both results, especially for upstream merges and PRs labeled `type:upstream`.

The `ue-rtsan` preset requires Clang 20 or newer. A future RTSan job must install `clang-20` and `libclang-rt-20-dev`
for the compiler selected by the preset. See [testing.md](testing.md#build-presets).

The Ubuntu apt mirror delayed dependency installation by 41 minutes in one `C/C++ CI` run on #164. If the delay recurs,
consider caching apt packages or using a prebuilt image.

### UE nightly checks

[UE nightly](../../.github/workflows/ue_nightly.yml) runs only on `workflow_dispatch`. Start it manually from GitHub
Actions or let external automation dispatch it on a schedule. GitHub requires the workflow on the default branch before
it can be dispatched.

- `tsan` builds and tests with the `ue-tsan` preset on Ubuntu 24.04, sets `vm.mmap_rnd_bits=28` for ThreadSanitizer, and
  uploads the `junit-ue-tsan` artifact.
- `coverage` builds and tests with the `ue-gcov` preset on Ubuntu 24.04. It uploads `ue-coverage`, with a gcovr HTML
  report and text summary for `lib/ue/`, `include/ocudu/ue/`, `apps/ue/`, `lib/nas/`, and `include/ocudu/nas/`.
- `stress-loopback` runs 100,000 SDUs per direction with each of the `ue-asan` and `ue-tsan` presets. Failed runs upload
  the stress executable's output, including its seed. The executable reads Linux RSS from `/proc/self/smaps_rollup`
  at 25% and 100%, after draining both directions and releasing recycled buffers. It allows 16 MiB of growth for
  allocator overhead and 32 MiB under TSan to account for shadow and trace memory. The executable defaults to an
  8 MiB ASan quarantine to bound its effect on RSS.
- `fuzz-long` (#62, #63, #80), `e2e-open5gs` (#89), and `e2e-zmq` (#134) stay disabled until their enabling issues are
  implemented.

If any nightly check fails on `main`, `report-failure` opens a `Nightly failure` issue or comments on the existing open
issue created by `github-actions[bot]`. The report includes the ref, commit SHA, failed jobs, and run link.

## Other inherited automation

| Path                         | Used here | Notes                                                                                                                                                           |
| ---------------------------- | --------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `.gitlab-ci.yml`, `.gitlab/` | No        | Upstream GitLab CI; GitHub ignores it. Kept unchanged for clean upstream merges (ADR 0001)                                                                      |
| `.coderabbit.yaml`           | No        | Only read if the CodeRabbit GitHub App is installed for the repository; it is not                                                                               |
| `.githooks/`                 | Optional  | Only active after `git config core.hooksPath .githooks`: `pre-commit` runs clang-format on staged C/C++ files; the other hooks manage GitLab merge-request refs |
| `.oss-scanner/`              | No        | Image for the upstream OSS scanner, built only by `.gitlab-ci.yml`                                                                                              |
| `docker/`                    | Partly    | `ccpp.yml` and `ue_pr.yml` use `docker/scripts/`. `docker/open5gs/` is the base of the nightly Open5GS test (#89).                                              |

## Building and testing only the UE

`ENABLE_UE` (default `ON`) adds the UE libraries, the `oue` application and the UE tests. Every UE target adds itself to
the custom target `ue_all`, and every UE test has the label `ue` plus an area label ([testing.md](testing.md)):

```sh
cmake --build build --target ue_all
ctest --test-dir build -L '^ue$'
```

`-DENABLE_UE=OFF` leaves the OCUDU build as upstream.
