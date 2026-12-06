<!--
SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
SPDX-License-Identifier: BSD-3-Clause-Open-MPI
-->

# OCUDU UE development image

The Ubuntu 24.04 image includes GCC, G++, Clang with sanitizer runtimes, CMake, Ninja, ccache, clang-format 21,
REUSE and the OCUDU build dependencies. Run these commands from the repository root on an x86-64 host with
`x86-64-v3` support.

```sh
docker build -t ocudu-ue-dev:local -f docker/ue/Dockerfile .
docker run --rm -it --user "$(id -u):$(id -g)" \
  --mount "type=bind,source=$PWD,target=/work" \
  -e CCACHE_DIR=/work/build-ue-ccache ocudu-ue-dev:local
```

The container starts in `/work`. The bind mount keeps source and build outputs on the host, and running with your
UID and GID keeps build outputs writable by your host user. CMake uses ccache automatically. The cache directory in
the command above persists across containers.

From a linked Git worktree, add `--mount "type=bind,source=$git_common_dir,target=$git_common_dir,readonly"` to
`docker run`, with `git_common_dir=$(git rev-parse --path-format=absolute --git-common-dir)` set on the host.
This makes Git metadata available for build versioning and lets REUSE honor Git's ignore rules.

```sh
cmake --preset ue-asan && cmake --build --preset ue-asan && ctest --preset ue-asan
reuse lint
clang-format --dry-run --Werror apps/ue/ue.cpp
```

Use `ue-tsan`, `ue-gcov` or `ue-release` in all three CMake and CTest commands for the other build modes. On hosts with
limited memory, set `CMAKE_BUILD_PARALLEL_LEVEL` to a smaller job count, such as `2`. See the
[development environment guide](../../docs/ue/dev-environment.md) for the separate gNB and Open5GS smoke test.

## Sanitizers on Ubuntu 24.04 hosts

Keep Docker's default sandbox for the first run. If LeakSanitizer reports a fatal error because `ptrace` is
restricted, rerun the container with `--security-opt seccomp=unconfined` on a trusted development host. If the host
still restricts `ptrace`, pass `-e ASAN_OPTIONS=detect_leaks=0` to `docker run`. This skips LeakSanitizer while keeping
ASan and UBSan enabled. Apply the setting before building as the build can run GoogleTest discovery. See the
[LeakSanitizer options](https://github.com/google/sanitizers/wiki/AddressSanitizerLeakSanitizer).

An ASan shadow-memory mapping failure is separate from `ptrace`. Ubuntu 24.04 hosts can use high mmap randomization
(`sysctl vm.mmap_rnd_bits`), which can cause startup failures with some sanitizer runtimes. For GCC ASan, try
configuring a fresh preset build with `CC=clang CXX=clang++ cmake --preset ue-asan --fresh`. A host administrator can
also use a dedicated lab host with `vm.mmap_rnd_bits=28` if the sanitizer runtime needs it. See the
[sanitizer report on high mmap randomization](https://github.com/google/sanitizers/issues/1614).
