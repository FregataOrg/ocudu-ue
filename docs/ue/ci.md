# CI and inherited automation

## GitHub Actions workflows

| Workflow                                  | Runs on                                 | Content                                                                                                                                |
| ----------------------------------------- | --------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------------- |
| `C/C++ CI` (`.github/workflows/ccpp.yml`) | Every push to any branch; manual        | Whole tree with gcc, Release, `-march=x86-64-v3`; all unit tests. About 6 minutes with a warm ccache                                   |
| `UE quality check` (`ue_quality.yml`)     | Pull requests, pushes to `main`; manual | Tests of the libraries the UE reuses (see `REUSE_TEST_DIRS`) and the UE tests (`ue_all`, label `ue`) with clang, Debug, ASan and UBSan |
| `Docker Builder` (`docker.yml`)           | Disabled in the repository settings     | Inherited from upstream; would publish RAN images to the upstream Docker Hub namespace                                                 |

A newer push to the same branch cancels a running `C/C++ CI` build, except on `main`. Scheduled runs (nightly Open5GS
tests, upstream monitoring) are started by automation outside this repository through `workflow_dispatch` (ADR 0001). No
status check is required by the branch ruleset of `main`; reviewers check the results.

Both workflows build with a fixed ISA (`x86-64-v3`) and keep the ISA in their ccache keys: hosted runners differ in CPU,
and objects built with `-march=native` on one runner can crash with SIGILL on another (#159, #160).

`ccpp.yml` and `docker.yml` are upstream files. `ccpp.yml` carries small fork-only changes (ccache, ISA, concurrency,
manual trigger); `docker.yml` is unchanged and disabled through the Actions settings instead, so that upstream merges do
not conflict. UE container images, when needed, get their own workflow.

## Other inherited automation

| Path                         | Used here | Notes                                                                                                                                                           |
| ---------------------------- | --------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `.gitlab-ci.yml`, `.gitlab/` | No        | Upstream GitLab CI; GitHub ignores it. Kept unchanged for clean upstream merges (ADR 0001)                                                                      |
| `.coderabbit.yaml`           | No        | Only read if the CodeRabbit GitHub App is installed for the repository; it is not                                                                               |
| `.githooks/`                 | Optional  | Only active after `git config core.hooksPath .githooks`: `pre-commit` runs clang-format on staged C/C++ files; the other hooks manage GitLab merge-request refs |
| `.oss-scanner/`              | No        | Image for the upstream OSS scanner, built only by `.gitlab-ci.yml`                                                                                              |
| `docker/`                    | Partly    | `docker/scripts/` is used by `ccpp.yml`; `docker/open5gs/` is the base of the nightly Open5GS test (#89)                                                        |

## Building and testing only the UE

`ENABLE_UE` (default `ON`) adds the UE libraries, the `oue` application and the UE tests. Every UE target adds itself to
the custom target `ue_all`, and every UE test has the label `ue` plus an area label ([testing.md](testing.md)):

```sh
cmake --build build --target ue_all
ctest --test-dir build -L '^ue$'
```

`-DENABLE_UE=OFF` leaves the OCUDU build as upstream.
