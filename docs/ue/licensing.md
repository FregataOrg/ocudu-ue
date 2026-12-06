# UE licensing

New UE files use `BSD-3-Clause-Open-MPI`. The REUSE license entry in [`LICENSES/`](../../LICENSES/) links to
[`LICENSE`](../../LICENSE). The `$COPYRIGHT$` and `$HEADER$` placeholders are part of the standard license text. The
`OCUDU contributors` line refers to the copyright holders listed in [`CONTRIBUTORS.md`](../../CONTRIBUTORS.md).

## New C++ files

Use the following header for files authored in 2026. Use the year of authorship for files created in later years.

```cpp
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
```

For files implementing 3GPP specifications, use the header below, as in
[`ue_cap_utils.h`](../../include/ocudu/rrc/ue_cap_utils.h).

```cpp
// SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
// SPDX-License-Identifier: BSD-3-Clause-Open-MPI
// Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
```

## New CMake, YAML and Python files

Use `#` comments. If a script has a shebang, place the header immediately after it.

```text
# SPDX-FileCopyrightText: Copyright (C) 2026 OCUDU contributors
# SPDX-License-Identifier: BSD-3-Clause-Open-MPI
```

For files implementing 3GPP specifications, append this line to the header.

```text
# Portions of this file may implement 3GPP specifications, which may be subject to additional licensing requirements.
```

## New Markdown files

Start the document with its title. [`docs/ue/REUSE.toml`](REUSE.toml) supplies the copyright and license for Markdown
directly under `docs/ue/` and `docs/ue/adr/`. Its `closest` precedence overrides the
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

## Existing upstream files

Preserve the existing header. When substantially extending a file, add the `OCUDU contributors` copyright line directly
below the original copyright line if the contributor line is absent. Keep the original copyright, license and any 3GPP
notice. See the [OCUDU Code Contribution Guide](https://docs.ocudu.org/dev_guide/contributing_guide/#licensing).

The [OCUDU annotation script](../../.gitlab/ci/static/annotate_headers.sh) uses
[`.reuse/annotate-alt.txt`](../../.reuse/annotate-alt.txt) to select the `header-alt` template when it runs
`reuse annotate`. That template includes the 3GPP notice. The path list covers `include/ocudu/ue/`, `lib/ue/`,
`include/ocudu/nas/` and `lib/nas/`. The script skips Markdown, which uses the REUSE annotations described above.

## Third-party dependencies and references

Link UE targets only against dependencies available under compatible permissive terms, such as MIT, BSD or Apache-2.0.
Never copy or translate GPL or AGPL source into this repository. Consult AGPL reference implementations only to resolve
the interpretation of a specification clause, and list each file read under `References consulted` in the pull request.
AGPL test binaries may run as external processes. Keep them outside the repository. Issue
[#2](https://github.com/FregataOrg/ocudu-ue/issues/2) tracks the detailed clean-room policy.

## License check

Run `reuse lint` at the repository root. The UE pull-request lint job in
[#8](https://github.com/FregataOrg/ocudu-ue/issues/8) will run the same command against the full checkout and fail if
REUSE reports missing or invalid licensing metadata.

```sh
reuse lint
```
