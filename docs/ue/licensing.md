# UE licensing

New UE files use `BSD-3-Clause-Open-MPI`. The REUSE license entry in [`LICENSES/`](../../LICENSES/) links to
[`LICENSE`](../../LICENSE). The `$COPYRIGHT$` and `$HEADER$` placeholders are part of the standard license text. The
`OCUDU contributors` line refers to the copyright holders listed in [`CONTRIBUTORS.md`](../../CONTRIBUTORS.md).

## Headers for new files

Use `COPYRIGHT_YEAR` from [`.reuse/annotate-env.txt`](../../.reuse/annotate-env.txt), currently `2026`. The
[OCUDU annotation script](../../.gitlab/ci/static/annotate_headers.sh) records the upstream plan to use a
`2026-<current year>` range starting in 2027.

[`.reuse/annotate-alt.txt`](../../.reuse/annotate-alt.txt) is the single source of truth for the 3GPP notice. For new
files with inline headers, use the notice when the repository-relative path matches a pattern in that file. The script
selects `header-alt` for matches and `header-default` for all other paths. The patterns cover `apps/`,
`include/ocudu/ue/`, `lib/ue/`, `include/ocudu/nas/` and `lib/nas/`. Unanchored patterns such as `/mac/` and `/rrc/`
also match those directory names in test paths.

From the repository root, review the paths added in your branch's commits and pipe that list to the script. This limits
header updates to files added on the branch. Running the script with `--scan` or with a terminal as standard input scans
the entire tree and can rewrite upstream headers.

```sh
git diff --name-only --diff-filter=A main... | bash .gitlab/ci/static/annotate_headers.sh
```

### C++

Use this header for paths that select `header-default`.

```cpp
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
```

For paths that select `header-alt`, use this header, as in [`ue_cap_utils.h`](../../include/ocudu/rrc/ue_cap_utils.h).

```cpp
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
```

### CMake, YAML and Python

Use `#` comments. If a script has a shebang, place the header immediately after it.

```text
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
```

For paths that select `header-alt`, append this line to the header.

```text
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
```

## New Markdown files

The annotation script skips Markdown. Start the document with its title. [`docs/ue/REUSE.toml`](REUSE.toml) supplies the
copyright and license for `*.md`, `adr/*.md`, and `audit/*.md` under `docs/ue/`. Its `closest` precedence overrides the
[root Markdown annotation](../../REUSE.toml), which attributes Markdown and MDX to Software Radio Systems Limited.
[`docs/ue/planning/REUSE.toml`](planning/REUSE.toml) supplies the annotations for the planning archive.

For a new documentation directory, add an annotation like this to `docs/ue/REUSE.toml` with the path relative to
`docs/ue/`. The example covers Markdown directly under `docs/ue/guide/`.

```toml
[[annotations]]
path = ["guide/*.md"]
precedence = "closest"
SPDX-FileCopyrightText = "Copyright (C) 2026 OCUDU contributors"
SPDX-License-Identifier = "BSD-3-Clause-Open-MPI"
```

For UE Markdown outside `docs/ue/`, put a `REUSE.toml` in the directory that owns the files and use paths relative to
that directory. Follow the examples in [`.github/ISSUE_TEMPLATE/REUSE.toml`](../../.github/ISSUE_TEMPLATE/REUSE.toml)
and [`.claude/skills/REUSE.toml`](../../.claude/skills/REUSE.toml).

## New files without inline headers

For JSON, CSV, binary test vectors and PCAPs, use a `.license` sidecar named after the full filename, as in
[`CMakePresets.json.license`](../../CMakePresets.json.license), or annotate the files in the directory's `REUSE.toml`.

## Existing upstream files

Preserve the existing header. When substantially extending a file, add the `OCUDU contributors` copyright line directly
below the original copyright line if the contributor line is absent. Keep the original copyright, license and any 3GPP
notice. See the [OCUDU Code Contribution Guide](https://docs.ocudu.org/dev_guide/contributing_guide/#licensing).

## Third-party dependencies and references

Code added to this repository and mandatory UE dependencies must use compatible permissive license terms. Inherited
optional backends such as UHD, ZeroMQ, FFTW and MKL remain controlled by OCUDU's `ENABLE_*` CMake options. Issue
[#15](https://github.com/FregataOrg/ocudu-ue/issues/15) tracks their licenses and the consequences for distributing
binaries in `docs/ue/third-party.md`.

Follow the [clean-room policy](clean-room.md) when consulting reference implementations or using external test tools.
Only copy or translate third-party material from projects with confirmed compatible permissive licenses, with
attribution and maintainer approval recorded on the pull request.

## License check

Run `reuse lint` at the repository root. The UE pull-request lint job in
[#8](https://github.com/FregataOrg/ocudu-ue/issues/8) will run the same command against the full checkout and fail if
REUSE reports missing or invalid licensing metadata.

```sh
reuse lint
```
